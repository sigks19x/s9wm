---
title: Using s9wm with Kusanagi
description: s9wm is built to run under the Kusanagi desktop shell. How the two fit together and how to set them up.
---

s9wm manages windows; it doesn't draw a bar, launcher or wallpaper. That part is
[Kusanagi](https://github.com/sigks19x/Kusanagi), a Wayland shell written in Rust and drawn in
software: bar, launcher, overview, control center, notifications, clipboard history, wallpapers
with colours taken from them, a lock screen, a game bar and a settings window for all of it.
Kusanagi runs on other compositors and s9wm works with any layer-shell bar, but this is the pair
both are tested on.

![Kusanagi's launcher on s9wm](screenshots/launcher.jpg)

## How they fit together

| | Kusanagi | s9wm |
|---|---|---|
| Tags | the workspace module in the bar, live | `ext-workspace` and IPC |
| Overview | Super+Tab: every tag of every monitor, windows to scale; drag to move, middle click or Delete closes | IPC, window geometry |
| Keys | settings → keys, written to `~/.config/kusanagi/s9wm/binds.conf`; Super+/ lists them with your own binds | a key you bind in `config.conf` wins |
| Window rules | settings → windows: floating apps, picture-in-picture, apps hidden from screen sharing | `~/.config/kusanagi/s9wm/rules.conf`, `shield_when_capture` |
| Screens | settings → screens (needs `wlr-randr`) | `monitor_rule` lines in `monitors.conf`, the last match wins |
| Gaps and borders | settings → windows, applied while you drag | `s9msg dispatch setoption`, saved to `look.conf` |
| Colours | border, focus and urgent colours follow the palette | `colors.conf` |
| Game mode | automatic for games, the game bar (Super+Shift+G) or `kusanagi msg gamemode toggle` | `gamemode_apps`: pauses effects, caps other monitors, restores everything after |
| VRR | settings → games | `gamemode_vrr`, only on the game's monitor |
| Lock | Kusanagi is the locker | if it crashes, the session stays locked until it is back |

## Setup

1. Install s9wm ([installation](installation.md)) and Kusanagi
   ([its README](https://github.com/sigks19x/Kusanagi#install)).
2. Copy [`examples/kusanagi.conf`](../examples/kusanagi.conf) to `~/.config/s9wm/kusanagi.conf`
   and add this line to the end of `~/.config/s9wm/config.conf`:

   ```ini
   source=~/.config/s9wm/kusanagi.conf
   ```

   It starts Kusanagi, keeps blur and open animations off its panels (Kusanagi animates them
   itself) and pulls in the keys, window settings, screens and rules you set in Kusanagi.
3. Log out and pick s9wm, or run `s9wm-session` from a TTY. Kusanagi's first-run setup takes it
   from there.
