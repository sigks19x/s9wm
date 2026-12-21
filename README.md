# s9wm

A tiling Wayland compositor built on wlroots and scenefx. Tags instead of workspaces, a dozen
layouts, blur and animations, and a render loop tuned for high refresh rates, 8 kHz mice and games.

It is built together with [Kusanagi](https://github.com/sigks19x/Kusanagi), which draws the bar,
launcher, lock screen and the rest of the desktop around it. Any layer-shell bar works too.

![s9wm with Kusanagi](docs/screenshots/workflow.jpg)

[Install](docs/installation.md) ·
[Quick start](docs/quick-start.md) ·
[With Kusanagi](docs/kusanagi.md) ·
[Performance and games](docs/performance.md) ·
[IPC](docs/ipc.md) ·
[All docs](docs/)

## Why another one

Mostly because of the hardware it runs on.

On NVIDIA, the cursor plane only takes linear buffers, so most wlroots compositors fall back to a
software cursor and redraw the screen, blur included, on every mouse move. s9wm writes the cursor
image to the plane from the CPU, so moving the mouse costs nothing.

An 8 kHz mouse sends 8000 events a second. s9wm batches hit testing and hover to
`pointer_coalesce_ms` (1 ms by default) while keeping relative motion for games per event, and
flushes pending motion before every click, scroll and key.

It measures how long a frame takes to draw and starts just before the deadline, so the frame on
screen is as fresh as it can be. A window can ask for its frame callback later with the
`max_render_time` rule. The main thread runs at real-time priority, so the cursor stays smooth
while a build or a game is using every core. When only the cursor moved, nothing is rendered.

## Games

- Game mode turns on by itself when a game has focus: blur, shadows and animations pause, other
  monitors drop to 30 fps, and everything comes back when you leave.
- `gamemode_vrr` enables adaptive sync on the game's monitor only, while it is fullscreen.
- `game_resolution:1920x1080` renders a heavy game below native and scales it up, with mouse input
  mapped back exactly.
- `s9msg get scanout` tells you whether a fullscreen window goes straight to the display or tears,
  and if not, what is in the way.

## Everyday things

- Unplug a monitor and its windows move to free tags. Plug it back in and they return, matched by
  make, model and serial, so a different port or dock still works.
- Virtual outputs of any size for Sunshine or VNC:
  `s9msg dispatch create_virtual_output,stream,2560x1440@120`.
- `s9msg get stats` shows frames drawn and skipped, missed deadlines and CPU time per monitor.
- If the screen locker crashes, the session stays locked until a new locker takes over.
- Per-tag layouts (tile, scroller, monocle, grid, deck, dwindle, vertical stacks), an overview,
  scratchpads, window groups, swallowing, rounded corners, Xwayland, text-input v2/v3 for fcitx5
  and IBus, and a JSON IPC with event streams.

## Install

You need wlroots 0.20, scenefx 0.5, wayland, wayland-protocols, libinput, libxkbcommon, pcre2,
pixman, cjson, pango, cairo, libdrm, libdisplay-info, and xcb with xcb-icccm for Xwayland.

```sh
git clone https://github.com/sigks19x/s9wm
cd s9wm
meson setup build --prefix=/usr
ninja -C build
sudo ninja -C build install
```

Then pick s9wm in your display manager, or run `s9wm-session` from a TTY. The
[installation guide](docs/installation.md) covers building wlroots and scenefx and the Nix flake.

`meson test -C build` starts a headless s9wm on two outputs and checks configs, windows, tags,
the session lock and a clean exit.

## Configuration

`~/.config/s9wm/config.conf` is reloaded when you save it. `s9wm -p` checks a config without
starting anything, and mistakes show up on screen.

```ini
gamemode_vrr=1
vrr_cursor_min_fps=30
hidden_render_fps=15

window_rule=game_resolution:1920x1080,app_id:steam_app_.*
window_rule=max_render_time:4,app_id:cs2

source=~/.config/s9wm/kusanagi.conf
```

| | |
|---|---|
| Session environment | `~/.config/s9wm/env`, one `export NAME=value` per line |
| Session log | `~/.local/state/s9wm/session.log` |
| IPC | `s9msg get …`, `s9msg dispatch …`, `s9msg watch …` (`man s9msg`) |
| Software cursor | `S9WM_SOFTWARE_CURSOR=1` |

More in [configuration](docs/configuration/basics.md), [monitors](docs/configuration/monitors.md),
[input](docs/configuration/input.md), [layouts](docs/window-management/layouts.md),
[window rules](docs/window-management/rules.md), [key bindings](docs/bindings/keys.md) and
[effects](docs/visuals/effects.md).

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). s9wm builds on dwl, dwm, tinywl and sway, credited
there, and on [wlroots](https://gitlab.freedesktop.org/wlroots/wlroots) and
[scenefx](https://github.com/wlrfx/scenefx).
