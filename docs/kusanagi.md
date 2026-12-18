---
title: Using s9wm with Kusanagi
description: s9wm is built to run under the Kusanagi desktop shell. How the two fit together and how to set them up.
---

s9wm manages windows; it doesn't draw a bar, launcher or wallpaper. The desktop around it is
[**Kusanagi**](https://github.com/sigks19x/Kusanagi-Shell), a light native Wayland shell (Rust, drawn in
software, around 15 MB of RAM) developed alongside s9wm: bar, launcher, overview, control center,
notifications, clipboard history, wallpapers with colours picked from them, lock screen, greetd
login screen and a full Settings app.
Kusanagi also runs on other compositors, and s9wm works with any layer-shell bar, but this is
the combination both are built and tested on.

![Kusanagi's launcher on s9wm](screenshots/launcher.jpg)

## How they fit together

| | Kusanagi | s9wm |
|---|---|---|
| **Tags** | Workspace widget in the bar, live | `ext-workspace` and IPC |
| **Overview** | Super+Tab or *overview* in the launcher: every tag of every monitor as a card, windows to scale; drag to move, middle click or Delete closes | IPC, window geometry |
| **Window rules** | Settings → Desktop → Windows: floating apps, media and picture-in-picture, apps kept out of screen sharing; click an open window's chip to add it | `~/.config/kusanagi/s9wm/rules.conf`, `shield_when_capture` |
| **Screens** | Settings → Desktop → Screens (needs `wlr-randr`) | `monitor_rule` lines in `monitors.conf`; the last matching rule wins |
| **Gaps & borders** | Settings → Display → Windows, applied as you drag | `s9msg dispatch setoption`, saved to your config |
| **Colours** | Settings → Appearance → Other apps → *s9wm window borders* | Borders, focus, urgent, groups and tab bars follow the wallpaper |
| **Game mode** | Super+G or automatic for games (Steam, gamescope and your own app ids); adds Feral GameMode | `gamemode_apps`: pauses effects, caps other monitors, restores everything after; games get no border, fullscreen and tearing if you like |
| **VRR** | Settings → Game mode → *Variable refresh rate* (s9wm only) | `gamemode_vrr`, only on the game's monitor |
| **Login** | greetd login screen with an s9wm session | `s9wm-session` with `~/.config/s9wm/env` and a session log |

## Setup

1. Install s9wm ([installation](installation.md)) and Kusanagi
   ([its README](https://github.com/sigks19x/Kusanagi-Shell#install)).
2. Copy [`examples/kusanagi.conf`](../examples/kusanagi.conf) to `~/.config/s9wm/kusanagi.conf`
   and add this line to the end of `~/.config/s9wm/config.conf`:

   ```ini
   source=~/.config/s9wm/kusanagi.conf
   ```

   It starts Kusanagi, keeps its panels free of blur and open animations (Kusanagi animates them
   itself), and binds Super+Space (launcher), Super+Tab (overview), Super+I (settings), Super+V (clipboard),
   Super+N (notifications), Super+L (lock), Super+G (game mode), Super+` (power menu),
   Print / Super+Shift+S (screenshots) and the media and brightness keys.
3. In Kusanagi's Settings → Appearance → Other apps, tick **s9wm window borders** so window
   borders follow your wallpaper.
4. Log out and pick **s9wm**, or run `kusanagi greeter install` once for Kusanagi's own login screen.

The full guide, with troubleshooting, is
[Kusanagi on s9wm](https://github.com/sigks19x/Kusanagi-Shell/blob/main/docs/s9wm.md).
