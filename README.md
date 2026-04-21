# asciilock

Animated ASCII screen locker for X11. Written in C, inspired by [slock](https://tools.suckless.org/slock/).

![asciilock](https://img.shields.io/badge/platform-FreeBSD%20%7C%20Linux-blue)

## Features

- Animated ASCII background that glitches on every keypress
- 12 color themes (matrix, amber, cyan, red, purple, blue, white, pink, orange, yellow, gray, just-black)
- Caps Lock indicator
- No input / access denied / verifying feedback
- Multi-monitor support (Xinerama)
- No suid required — uses PAM with `unix-selfauth-helper` (FreeBSD) or `pam_unix` (Linux)
- Rate limiting on failed attempts
- Double-buffered rendering (flicker-free)
- Configurable via `config.h` (suckless-style)

## Dependencies

- Xlib, Xft, Xinerama, XKB
- PAM
- JetBrains Mono font (or change in `config.h`)
- FreeBSD: `unix-selfauth-helper` (`pkg install unix-selfauth-helper`)
- Linux: `libbsd` (only on glibc < 2.36)

## Install

### FreeBSD

```sh
pkg install unix-selfauth-helper
make
doas make install
```

### Linux

```sh
# Debian/Ubuntu
sudo apt install libx11-dev libxft-dev libxinerama-dev libpam0g-dev libxext-dev fonts-jetbrains-mono

make
sudo make install
```

## Usage

```sh
asciilock                     # default (matrix green)
asciilock --theme amber       # retro amber
asciilock --theme cyan
asciilock --theme red
asciilock --theme purple
asciilock --theme blue
asciilock --theme white
asciilock --theme pink
asciilock --theme orange
asciilock --theme yellow
asciilock --theme gray
asciilock --theme just-black  # plain black, no ASCII
```

Bind it to a key in your WM config. For dwm, add to `config.h`:

```c
{ MODKEY|ShiftMask, XK_l, spawn, SHCMD("asciilock") },
```

## Themes

All themes render random ASCII characters on a black background. Each keypress triggers animation — blocks shift horizontally, rows swap, and cells randomize.

`just-black` disables the ASCII grid entirely for a minimal look.

## Configuration

Edit `config.h` and recompile:

- Font names and sizes
- Color values for text, status, errors
- Character set used for ASCII grid
- Glitch intensity (`glitch_pct`)
- Add your own themes to the `themes[]` array

## Security

- No suid binary — authentication is handled by PAM via a minimal suid helper (`unix-selfauth-helper` on FreeBSD, `pam_unix.so` on Linux)
- Password buffer is zeroed with `explicit_bzero` after every auth attempt
- 2-second rate limit after failed attempts with input drain
- Keyboard/pointer grab retries indefinitely — never exits unlocked
- No global state for password — passed via PAM conversation data pointer
- No shell invocations, no format string usage with user input

## License

GPL-3.0
