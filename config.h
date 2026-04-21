/* asciilock config */

static const char *fontname    = "JetBrains Mono:size=14";
static const char *fontname_lg = "JetBrains Mono:size=56";
static const char *fontname_sm = "JetBrains Mono:size=16";

static const char *col_white   = "#ffffff";
static const char *col_dimwht  = "#cccccc";
static const char *col_red     = "#ff0000";
static const char *col_black   = "#000000";

static const char charset[] = "0123456789abcdef@#$<>|/~^*+=:;.!?_- ";
static const float glitch_pct  = 0.05;

struct theme {
	const char *name;
	const char *bright;  /* status text, bright accents */
	const char *dim;     /* ASCII grid background */
};

static const struct theme themes[] = {
	{ "matrix",   "#00ff41", "#003b0f" },
	{ "amber",    "#ffb000", "#3b2800" },
	{ "cyan",     "#00ffff", "#003b3b" },
	{ "red",      "#ff3333", "#3b0f0f" },
	{ "purple",   "#bf40ff", "#2a0f3b" },
	{ "blue",     "#4488ff", "#0f1e3b" },
	{ "white",    "#ffffff", "#333333" },
	{ "pink",     "#ff69b4", "#3b0f2a" },
	{ "orange",   "#ff6600", "#3b1a00" },
	{ "yellow",   "#ffff00", "#3b3b00" },
	{ "gray",     "#aaaaaa", "#222222" },
	{ "just-black", NULL,    NULL     },
};

#define DEFAULT_THEME "matrix"
#define NUM_THEMES (sizeof(themes) / sizeof(themes[0]))
