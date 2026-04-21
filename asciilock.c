/* asciilock - animated ASCII screen locker
 * Inspired by slock's grab/auth pattern.
 * Works on FreeBSD and Linux. Requires Xlib, Xft, Xinerama, PAM.
 */

#ifdef __linux__
#if defined(__GLIBC__) && (__GLIBC__ < 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ < 36))
#include <bsd/stdlib.h>  /* arc4random on glibc < 2.36 */
#endif
#endif

#include <ctype.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/select.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/Xinerama.h>
#include <X11/XKBlib.h>
#include <X11/Xft/Xft.h>

#include <security/pam_appl.h>

#include "config.h"

enum state { STATE_LOCKED, STATE_INPUT, STATE_VERIFY, STATE_DENIED, STATE_NOINPUT };

struct monitor {
	int x, y, w, h;
};

struct lock {
	Display *dpy;
	int screen;
	Window root, win;
	Pixmap buf;
	GC gc;
	XftDraw *xftdraw;
	XftFont *font, *font_lg, *font_sm;
	XftColor fg_green, fg_dim, fg_white, fg_dimwht, fg_red, bg;
	Cursor invisible;
	int cols, rows;
	int glyph_w, glyph_h;
	char *grid;
	int noascii;
	struct monitor *mons;
	int nmons;
	int sw, sh;
};

static void
die(const char *msg)
{
	fprintf(stderr, "asciilock: %s\n", msg);
	exit(1);
}

/* PAM auth */
static int
pam_conv_cb(int num_msg, const struct pam_message **msg,
            struct pam_response **resp, void *data)
{
	int i;
	const char *passwd = (const char *)data;
	*resp = calloc(num_msg, sizeof(struct pam_response));
	if (!*resp)
		return PAM_BUF_ERR;
	for (i = 0; i < num_msg; i++) {
		if (msg[i]->msg_style == PAM_PROMPT_ECHO_OFF ||
		    msg[i]->msg_style == PAM_PROMPT_ECHO_ON)
			(*resp)[i].resp = strdup(passwd);
	}
	return PAM_SUCCESS;
}

static int
authenticate(const char *user, const char *passwd)
{
	pam_handle_t *pamh;
	struct pam_conv conv = { pam_conv_cb, (void *)passwd };
	int ret;

	ret = pam_start("asciilock", user, &conv, &pamh);
	if (ret == PAM_SUCCESS)
		ret = pam_authenticate(pamh, 0);
	if (ret == PAM_SUCCESS)
		ret = pam_acct_mgmt(pamh, 0);
	pam_end(pamh, ret);
	return ret == PAM_SUCCESS;
}

/* Grid */
static void
init_grid(struct lock *lk)
{
	int i, total, clen;

	total = lk->cols * lk->rows;
	lk->grid = malloc(total);
	if (!lk->grid)
		die("malloc grid");
	arc4random_buf(lk->grid, total);
	clen = sizeof(charset) - 1;
	for (i = 0; i < total; i++)
		lk->grid[i] = charset[(unsigned char)lk->grid[i] % clen];
}

static void
mutate_grid(struct lock *lk)
{
	int clen, total, n, i, pos;

	clen = sizeof(charset) - 1;
	total = lk->cols * lk->rows;

	/* shuffle random horizontal blocks in random directions */
	int blocks = 8 + arc4random_uniform(8);
	for (i = 0; i < blocks; i++) {
		int row = arc4random_uniform(lk->rows);
		int start = arc4random_uniform(lk->cols);
		int blen = 10 + arc4random_uniform(lk->cols / 4);
		int shift = 1 + arc4random_uniform(5);
		int dir = arc4random_uniform(2) ? shift : -shift;
		int end = start + blen;
		if (end > lk->cols) end = lk->cols;
		char *rowp = lk->grid + row * lk->cols;
		/* shift block left or right with wrap */
		for (int c = start; c < end; c++) {
			int dst = ((c + dir) % lk->cols + lk->cols) % lk->cols;
			rowp[dst] = charset[arc4random_uniform(clen)];
		}
	}

	/* randomize scattered cells */
	n = (int)(total * glitch_pct) + arc4random_uniform(total / 10);
	for (i = 0; i < n; i++) {
		pos = arc4random_uniform(total);
		lk->grid[pos] = charset[arc4random_uniform(clen)];
	}

	/* randomly swap a few rows */
	for (i = 0; i < 3; i++) {
		int r1 = arc4random_uniform(lk->rows);
		int r2 = arc4random_uniform(lk->rows);
		if (r1 != r2) {
			char tmp[1024];
			int len = lk->cols < (int)sizeof(tmp) ? lk->cols : (int)sizeof(tmp);
			memcpy(tmp, lk->grid + r1 * lk->cols, len);
			memcpy(lk->grid + r1 * lk->cols, lk->grid + r2 * lk->cols, len);
			memcpy(lk->grid + r2 * lk->cols, tmp, len);
		}
	}
}

/* Drawing */
static void
draw_centered(struct lock *lk, XftFont *font, XftColor *color,
              int cx, int cy, const char *text)
{
	XGlyphInfo ext;

	XftTextExtentsUtf8(lk->dpy, font, (const FcChar8 *)text,
	                   strlen(text), &ext);
	XftDrawStringUtf8(lk->xftdraw, color, font,
	                  cx - ext.width / 2, cy + font->ascent / 2,
	                  (const FcChar8 *)text, strlen(text));
}

static void
draw(struct lock *lk, enum state st)
{
	int r, x, y, m;
	char row[1024];
	time_t now;
	struct tm *tm;
	char timebuf[6], datebuf[32];
	struct monitor *mon;

	/* clear */
	XSetForeground(lk->dpy, lk->gc, BlackPixel(lk->dpy, lk->screen));
	XFillRectangle(lk->dpy, lk->buf, lk->gc, 0, 0, lk->sw, lk->sh);

	/* draw ASCII grid — full rows for performance */
	if (!lk->noascii) {
		for (r = 0; r < lk->rows; r++) {
			int len = lk->cols;
			if (len > (int)sizeof(row) - 1)
				len = sizeof(row) - 1;
			memcpy(row, lk->grid + r * lk->cols, len);
			row[len] = '\0';

			y = r * lk->glyph_h + lk->font->ascent;
			XftDrawStringUtf8(lk->xftdraw, &lk->fg_dim, lk->font,
			                  0, y, (const FcChar8 *)row, len);
		}
	}

	/* time */
	now = time(NULL);
	tm = localtime(&now);
	strftime(timebuf, sizeof(timebuf), "%H:%M", tm);
	strftime(datebuf, sizeof(datebuf), "%d %b %Y", tm);

	/* draw overlay centered on each monitor */
	for (m = 0; m < lk->nmons; m++) {
		mon = &lk->mons[m];
		x = mon->x + mon->w / 2;
		y = mon->y + mon->h / 2;

		draw_centered(lk, lk->font_lg, &lk->fg_white, x, y - 60, timebuf);
		draw_centered(lk, lk->font_sm, &lk->fg_dimwht, x, y, datebuf);
		draw_centered(lk, lk->font_sm, &lk->fg_green, x, y + 35,
		              "\xe2\x96\xb8 locked");
		if (st == STATE_VERIFY)
			draw_centered(lk, lk->font_sm, &lk->fg_green, x, y + 60,
			              "\xe2\x96\xb8 verifying...");
		if (st == STATE_DENIED)
			draw_centered(lk, lk->font_sm, &lk->fg_red, x, y + 60,
			              "\xe2\x96\xb8 access denied");
		if (st == STATE_NOINPUT)
			draw_centered(lk, lk->font_sm, &lk->fg_dimwht, x, y + 60,
			              "\xe2\x96\xb8 no input");

		/* caps lock indicator */
		{
			unsigned int n;
			XkbGetIndicatorState(lk->dpy, XkbUseCoreKbd, &n);
			if (n & 1)
				draw_centered(lk, lk->font_sm, &lk->fg_red, x, y + 85,
				              "\xe2\x96\xb8 caps lock");
		}
	}

	/* blit */
	XCopyArea(lk->dpy, lk->buf, lk->win, lk->gc,
	          0, 0, lk->sw, lk->sh, 0, 0);
	XFlush(lk->dpy);
}

/* Invisible cursor */
static Cursor
create_invisible_cursor(Display *dpy, Window win)
{
	Pixmap blank;
	XColor dummy;
	Cursor cursor;
	char data[1] = {0};

	memset(&dummy, 0, sizeof(dummy));
	blank = XCreateBitmapFromData(dpy, win, data, 1, 1);
	cursor = XCreatePixmapCursor(dpy, blank, blank, &dummy, &dummy, 0, 0);
	XFreePixmap(dpy, blank);
	return cursor;
}

/* Lock screen */
static void
lockscreen(struct lock *lk)
{
	XSetWindowAttributes wa;

	wa.override_redirect = 1;
	wa.background_pixel = BlackPixel(lk->dpy, lk->screen);
	lk->win = XCreateWindow(lk->dpy, lk->root, 0, 0, lk->sw, lk->sh, 0,
	                         DefaultDepth(lk->dpy, lk->screen),
	                         InputOutput,
	                         DefaultVisual(lk->dpy, lk->screen),
	                         CWOverrideRedirect | CWBackPixel, &wa);
	lk->invisible = create_invisible_cursor(lk->dpy, lk->win);
	XDefineCursor(lk->dpy, lk->win, lk->invisible);

	/* force full opacity so picom doesn't make it transparent */
	unsigned int opacity = 0xffffffff;
	Atom opacity_atom = XInternAtom(lk->dpy, "_NET_WM_WINDOW_OPACITY", False);
	XChangeProperty(lk->dpy, lk->win, opacity_atom, XA_CARDINAL, 32,
	                PropModeReplace, (unsigned char *)&opacity, 1);

	/* set window type so compositors treat it as a solid overlay */
	Atom wtype = XInternAtom(lk->dpy, "_NET_WM_WINDOW_TYPE", False);
	Atom splash = XInternAtom(lk->dpy, "_NET_WM_WINDOW_TYPE_SPLASH", False);
	XChangeProperty(lk->dpy, lk->win, wtype, XA_ATOM, 32,
	                PropModeReplace, (unsigned char *)&splash, 1);

	XMapRaised(lk->dpy, lk->win);

	/* grab keyboard and pointer — retry indefinitely, never leave unlocked */
	for (;;) {
		if (XGrabKeyboard(lk->dpy, lk->root, True, GrabModeAsync,
		                  GrabModeAsync, CurrentTime) == GrabSuccess)
			break;
		usleep(100000);
	}

	for (;;) {
		if (XGrabPointer(lk->dpy, lk->root, False,
		                 ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
		                 GrabModeAsync, GrabModeAsync, lk->win,
		                 lk->invisible, CurrentTime) == GrabSuccess)
			break;
		usleep(100000);
	}

	XSelectInput(lk->dpy, lk->root, SubstructureNotifyMask);
}

/* Event loop */
static void
run(struct lock *lk, const char *user)
{
	XEvent ev;
	char passwd[256] = {0};
	int len = 0;
	enum state st = STATE_LOCKED;
	int fd = ConnectionNumber(lk->dpy);
	fd_set fds;
	struct timeval tv;
	KeySym ksym;
	char buf[32];
	int num;
	int denied_timer = 0;

	draw(lk, st);

	for (;;) {
		FD_ZERO(&fds);
		FD_SET(fd, &fds);
		tv.tv_sec = 1;
		tv.tv_usec = 0;

		if (select(fd + 1, &fds, NULL, NULL, &tv) == 0) {
			/* timeout — redraw for clock, clear denied state */
			if ((st == STATE_DENIED || st == STATE_NOINPUT) &&
			    ++denied_timer >= 3) {
				st = STATE_LOCKED;
				denied_timer = 0;
			}
			draw(lk, st);
			continue;
		}

		while (XPending(lk->dpy)) {
			XNextEvent(lk->dpy, &ev);
			if (ev.type != KeyPress)
				continue;

			num = XLookupString(&ev.xkey, buf, sizeof(buf), &ksym, 0);

			if (ksym == XK_KP_Enter)
				ksym = XK_Return;

			if (IsModifierKey(ksym) || IsFunctionKey(ksym) ||
			    IsMiscFunctionKey(ksym) || IsPFKey(ksym) ||
			    IsPrivateKeypadKey(ksym))
				continue;

			switch (ksym) {
			case XK_Return:
				if (len == 0)
					break;
				st = STATE_VERIFY;
				draw(lk, st);
				if (authenticate(user, passwd)) {
					explicit_bzero(passwd, sizeof(passwd));
					return;
				}
				st = STATE_DENIED;
				denied_timer = 0;
				explicit_bzero(passwd, sizeof(passwd));
				len = 0;
				mutate_grid(lk);
				draw(lk, st);
				/* rate limit: 2s delay after failed attempt */
				usleep(2000000);
				/* drain any queued key events during delay */
				while (XPending(lk->dpy)) {
					XEvent discard;
					XNextEvent(lk->dpy, &discard);
				}
				break;
			case XK_Escape:
				explicit_bzero(passwd, sizeof(passwd));
				len = 0;
				st = STATE_LOCKED;
				break;
			case XK_BackSpace:
				if (len > 0) {
					passwd[--len] = '\0';
					if (len == 0)
						st = STATE_NOINPUT;
				}
				mutate_grid(lk);
				break;
			default:
				if (num && !iscntrl((unsigned char)buf[0]) &&
				    len + num < (int)sizeof(passwd) - 1) {
					memcpy(passwd + len, buf, num);
					len += num;
					passwd[len] = '\0';
					st = STATE_INPUT;
					mutate_grid(lk);
				}
				break;
			}
			draw(lk, st);
		}
	}
}

static const struct theme *
find_theme(const char *name)
{
	for (int i = 0; i < (int)NUM_THEMES; i++)
		if (strcmp(themes[i].name, name) == 0)
			return &themes[i];
	return NULL;
}

static void
usage(void)
{
	fprintf(stderr, "usage: asciilock [--theme name]\n");
	fprintf(stderr, "themes:");
	for (int i = 0; i < (int)NUM_THEMES; i++)
		fprintf(stderr, " %s", themes[i].name);
	fprintf(stderr, "\n");
	exit(1);
}

int
main(int argc, char *argv[])
{
	struct lock lk = {0};
	struct passwd *pw;
	XGlyphInfo ext;
	Colormap cmap;
	Visual *vis;
	XineramaScreenInfo *xi;
	const struct theme *th;
	const char *theme_name = DEFAULT_THEME;

	/* parse args */
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc)
			theme_name = argv[++i];
		else
			usage();
	}

	th = find_theme(theme_name);
	if (!th) {
		fprintf(stderr, "unknown theme: %s\n", theme_name);
		usage();
	}

	if (!(pw = getpwuid(getuid())))
		die("cannot get passwd entry");

	if (!(lk.dpy = XOpenDisplay(NULL)))
		die("cannot open display");

	lk.screen = DefaultScreen(lk.dpy);
	lk.root = RootWindow(lk.dpy, lk.screen);
	lk.sw = DisplayWidth(lk.dpy, lk.screen);
	lk.sh = DisplayHeight(lk.dpy, lk.screen);

	/* xinerama */
	if (XineramaIsActive(lk.dpy)) {
		xi = XineramaQueryScreens(lk.dpy, &lk.nmons);
		lk.mons = malloc(lk.nmons * sizeof(struct monitor));
		if (!lk.mons) die("malloc mons");
		for (int i = 0; i < lk.nmons; i++) {
			lk.mons[i].x = xi[i].x_org;
			lk.mons[i].y = xi[i].y_org;
			lk.mons[i].w = xi[i].width;
			lk.mons[i].h = xi[i].height;
		}
		XFree(xi);
	} else {
		lk.nmons = 1;
		lk.mons = malloc(sizeof(struct monitor));
		if (!lk.mons) die("malloc mons");
		lk.mons[0] = (struct monitor){0, 0, lk.sw, lk.sh};
	}

	/* fonts */
	lk.font = XftFontOpenName(lk.dpy, lk.screen, fontname);
	lk.font_lg = XftFontOpenName(lk.dpy, lk.screen, fontname_lg);
	lk.font_sm = XftFontOpenName(lk.dpy, lk.screen, fontname_sm);
	if (!lk.font || !lk.font_lg || !lk.font_sm)
		die("cannot load font");

	/* glyph metrics */
	XftTextExtents8(lk.dpy, lk.font, (const FcChar8 *)"M", 1, &ext);
	lk.glyph_w = ext.xOff;
	lk.glyph_h = lk.font->ascent + lk.font->descent;
	lk.cols = lk.sw / lk.glyph_w;
	lk.rows = lk.sh / lk.glyph_h;

	/* lock screen */
	lockscreen(&lk);

	/* back buffer */
	lk.buf = XCreatePixmap(lk.dpy, lk.win, lk.sw, lk.sh,
	                        DefaultDepth(lk.dpy, lk.screen));
	lk.gc = XCreateGC(lk.dpy, lk.buf, 0, NULL);
	lk.xftdraw = XftDrawCreate(lk.dpy, lk.buf,
	                            DefaultVisual(lk.dpy, lk.screen),
	                            DefaultColormap(lk.dpy, lk.screen));

	/* colors */
	cmap = DefaultColormap(lk.dpy, lk.screen);
	vis = DefaultVisual(lk.dpy, lk.screen);
	if (th->bright) {
		XftColorAllocName(lk.dpy, vis, cmap, th->bright, &lk.fg_green);
		XftColorAllocName(lk.dpy, vis, cmap, th->dim, &lk.fg_dim);
		lk.noascii = 0;
	} else {
		/* just-black: no ASCII, use green for status */
		XftColorAllocName(lk.dpy, vis, cmap, "#00ff41", &lk.fg_green);
		XftColorAllocName(lk.dpy, vis, cmap, "#000000", &lk.fg_dim);
		lk.noascii = 1;
	}
	XftColorAllocName(lk.dpy, vis, cmap, col_white, &lk.fg_white);
	XftColorAllocName(lk.dpy, vis, cmap, col_dimwht, &lk.fg_dimwht);
	XftColorAllocName(lk.dpy, vis, cmap, col_red, &lk.fg_red);
	XftColorAllocName(lk.dpy, vis, cmap, col_black, &lk.bg);

	/* grid */
	init_grid(&lk);

	/* run */
	run(&lk, pw->pw_name);

	/* cleanup */
	XftDrawDestroy(lk.xftdraw);
	XFreePixmap(lk.dpy, lk.buf);
	XUngrabKeyboard(lk.dpy, CurrentTime);
	XUngrabPointer(lk.dpy, CurrentTime);
	XDestroyWindow(lk.dpy, lk.win);
	XCloseDisplay(lk.dpy);
	free(lk.grid);
	free(lk.mons);

	return 0;
}
