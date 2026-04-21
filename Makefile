CC ?= cc
PREFIX ?= /usr/local

OS != uname -s

.if $(OS) == "Linux"
PREFIX   = /usr
PAMDIR   = /etc/pam.d
CFLAGS  += -Wall -O2 $$(pkg-config --cflags freetype2 x11 xft xinerama 2>/dev/null)
LDFLAGS += $$(pkg-config --libs x11 xext xft xinerama 2>/dev/null) -lpam
PAMFILE  = asciilock.pam.linux
.else
PAMDIR   = /usr/local/etc/pam.d
CFLAGS  += -Wall -O2 -I/usr/local/include -I/usr/local/include/freetype2
LDFLAGS += -L/usr/local/lib -lX11 -lXext -lXft -lXinerama -lpam
PAMFILE  = asciilock.pam
.endif

asciilock: asciilock.c config.h
	$(CC) $(CFLAGS) -o asciilock asciilock.c $(LDFLAGS)

clean:
	rm -f asciilock

install: asciilock
	install -m 0755 asciilock $(PREFIX)/bin/asciilock
	install -m 0644 $(PAMFILE) $(PAMDIR)/asciilock

uninstall:
	rm -f $(PREFIX)/bin/asciilock
	rm -f $(PAMDIR)/asciilock

.PHONY: clean install uninstall
