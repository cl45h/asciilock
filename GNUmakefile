CC ?= cc
PREFIX ?= /usr

CFLAGS  = -Wall -O2 $(shell pkg-config --cflags freetype2 x11 xft xinerama 2>/dev/null)
LDFLAGS = $(shell pkg-config --libs x11 xext xft xinerama 2>/dev/null) -lpam
PAMDIR  = /etc/pam.d

# libbsd for arc4random on glibc < 2.36
LDFLAGS += $(shell pkg-config --libs libbsd 2>/dev/null)
CFLAGS  += $(shell pkg-config --cflags libbsd 2>/dev/null)

asciilock: asciilock.c config.h
	$(CC) $(CFLAGS) -o $@ asciilock.c $(LDFLAGS)

clean:
	rm -f asciilock

install: asciilock
	install -m 0755 asciilock $(PREFIX)/bin/asciilock
	install -m 0644 asciilock.pam.linux $(PAMDIR)/asciilock

uninstall:
	rm -f $(PREFIX)/bin/asciilock
	rm -f $(PAMDIR)/asciilock

.PHONY: clean install uninstall
