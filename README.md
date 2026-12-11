<h1 align="center">s9wm</h1>

<p align="center">
  <b>A fast tiling Wayland compositor, made to run under <a href="https://github.com/sigks19x/Kusanagi-Shell">Kusanagi</a>.</b><br>
  Tags, a dozen layouts, blur and animations, and a frame pipeline tuned for high refresh rates, 8 kHz mice and games.
</p>

<p align="center">
  <a href="docs/installation.md">Install</a> ·
  <a href="docs/kusanagi.md">With Kusanagi</a> ·
  <a href="docs/performance.md">Performance &amp; gaming</a> ·
  <a href="docs/quick-start.md">Quick start</a> ·
  <a href="docs/ipc.md">IPC</a> ·
  <a href="docs/">All docs</a>
</p>

![s9wm with Kusanagi: three tiled terminals showing a Luau bar script, s9msg frame stats and an s9wm config](docs/screenshots/workflow.jpg)

## s9wm + Kusanagi

s9wm is one half of a desktop. It handles windows, and
[**Kusanagi**](https://github.com/sigks19x/Kusanagi-Shell) supplies everything around them: the bar,
launcher, control center, notifications, wallpapers, lock screen and login screen.
They're built side by side and talk to each other:

| Kusanagi does | s9wm does |
|---|---|
| Shows your tags in the bar, live | Exports tags over `ext-workspace` and its IPC |
| Settings → Window manager: gaps, borders, layouts | Applies them instantly through `s9msg`, keeps them in your config |
| Colours from your wallpaper | Window borders follow the palette (Settings → Appearance → Other apps → *s9wm window borders*) |
| Settings → Game mode, with a VRR switch | Suspends blur, shadows and animations, turns on adaptive sync for the game's monitor, and restores everything afterwards |
| Its own login screen (greetd) | `s9wm-session` starts the session, with its own env file and log |

s9wm works without Kusanagi (Waybar or any layer-shell bar runs fine), and Kusanagi runs on
other compositors too, but this pairing is the one both projects are tested on.
**[How to set them up together →](docs/kusanagi.md)**

<p align="center">
  <img src="docs/screenshots/desktop.jpg" width="49%" alt="Kusanagi bar on s9wm">
  <img src="docs/screenshots/control-center.jpg" width="49%" alt="Kusanagi control center on s9wm">
</p>

## Why s9wm

**Built for fast hardware**

- **A real hardware cursor on NVIDIA.** The NVIDIA cursor plane only takes LINEAR buffers,
  which the GPU can't render into, so other wlroots compositors fall back to a software
  cursor and redraw the whole screen, blur included, for every mouse move. s9wm uploads the
  cursor image to the plane from the CPU, so moving the mouse costs a plane move and nothing else.
- **8 kHz mice without the CPU bill.** Hit testing, hover and `wl_pointer` motion are batched to
  `pointer_coalesce_ms` (1 ms by default). Cursor movement and relative motion for games stay
  per event, and pending motion is flushed before every click, scroll and key.
- **Frame pacing.** s9wm learns how long a frame takes to draw and starts drawing just before
  the deadline, so clients get the freshest possible frame on screen. Clients can opt in too:
  the `max_render_time` rule sends a window its frame callback late enough to cut a frame of latency.
- **Real-time priority.** The main thread runs `SCHED_RR`, so the cursor and frames stay on time
  while a game or a build loads every core. Children (your apps) start at normal priority.
- **Cursor-only frames are cheap.** When only the cursor moved, s9wm skips rendering entirely.

**Built for games**

- **Game mode, built in.** While a game has focus, blur, shadows and animations pause, windows
  draw opaque, every pointer event is delivered, and other monitors are capped to 30 fps.
  Everything comes back exactly as it was.
- **VRR that behaves.** `gamemode_vrr` turns on FreeSync/G-Sync only on the game's monitor,
  only while it's fullscreen. `vrr_cursor_min_fps` keeps the cursor smooth when a game drops frames.
- **Render games below native, scale them up.** The window rule `game_resolution:1920x1080`
  makes a heavy game render at 1080p on a 1440p or 4K screen and stretches it; `game_filter:nearest`
  keeps pixel art sharp. Mouse input is mapped back exactly.
- **Know why a game isn't on the fast path.** `s9msg get scanout` tells you, per monitor, whether
  the fullscreen window goes straight to the screen (direct scanout) or tears, and what's in the way.

**Built for everyday use**

- **Unplug a monitor, keep your layout.** Windows from a monitor that goes away move to free
  tags instead of piling onto yours, and go back to their own monitor and tags when it returns.
  Matched by make, model and serial, so it works across ports and docks.
- **Virtual monitors of any size** for Sunshine/VNC streaming:
  `s9msg dispatch create_virtual_output,stream,2560x1440@120`.
- **Frame stats you can read.** `s9msg get stats` shows frames drawn, skipped, cursor-only,
  missed deadlines and CPU time per monitor.
- **Smooth resizing of slow apps.** Drag resizing waits for the app to catch up instead of
  flooding it with sizes it can't draw yet.
- **Windows hidden on other tags stay cheap.** Windows with `force_render` (a stream preview, a
  video) keep drawing at `hidden_render_fps` on their own timer without redrawing your monitors.

**And the full tiling toolkit**

Tags instead of workspaces, per-tag layouts (tile, scroller, monocle, grid, deck, dwindle,
vertical stacks and more), an overview, scratchpads, window groups, swallowing, blur, shadows,
rounded corners, smooth animations, hot-reloaded config, Xwayland, text-input v2/v3
(fcitx5, IBus), `xdg-system-bell-v1`, `xdg-toplevel-icon-v1` and a JSON IPC with event
subscriptions.

## Install

```sh
git clone https://github.com/sigks19x/s9wm
cd s9wm
meson setup build --prefix=/usr
ninja -C build
sudo ninja -C build install
```

Dependencies: wlroots 0.20, scenefx 0.5, wayland, wayland-protocols, libinput, libxkbcommon,
pcre2, pixman, cjson, pango/cairo, libdrm, libdisplay-info, and xcb/xcb-icccm for Xwayland.
The [installation guide](docs/installation.md) covers building wlroots and scenefx, starting a session, and the Nix flake.

Then pick **s9wm** in your display manager (or Kusanagi's login screen), or run `s9wm-session`
from a TTY.

## At a glance

| | |
|---|---|
| Config | `~/.config/s9wm/config.conf` (or `config.toml`), reloaded on save; defaults in `/etc/s9wm/` |
| Check a config | `s9wm -p [-c file]` |
| Session environment | `~/.config/s9wm/env`, `export NAME=value` lines (GPU driver variables, toolkit hints) |
| Session log | `~/.local/state/s9wm/session.log` |
| IPC | `s9msg get …`, `s9msg dispatch …`, `s9msg watch …` (see `man s9msg`) |
| Config errors | Shown on screen by `s9nag` |
| Desktop name | `XDG_CURRENT_DESKTOP=s9wm`; portals use `s9wm-portals.conf` |
| Software cursor | `S9WM_SOFTWARE_CURSOR=1` turns the NVIDIA hardware cursor path off |

A config that shows off the performance side:

```ini
# ~/.config/s9wm/config.conf
gamemode_vrr=1            # adaptive sync on the game's monitor
realtime=1                # main thread at real-time priority (default)
vrr_cursor_min_fps=30     # keep the cursor smooth under VRR
hidden_render_fps=15

window_rule=game_resolution:1920x1080,app_id:steam_app_.*
window_rule=max_render_time:4,app_id:cs2

source=~/.config/s9wm/kusanagi.conf   # Kusanagi's autostart, keys and layer rules
```

## Documentation

- [Installation](docs/installation.md) · [Quick start](docs/quick-start.md) · [FAQ](docs/faq.md)
- [Using s9wm with Kusanagi](docs/kusanagi.md)
- [Performance & gaming](docs/performance.md)
- Configuration: [basics](docs/configuration/basics.md), [monitors](docs/configuration/monitors.md),
  [input](docs/configuration/input.md), [miscellaneous](docs/configuration/miscellaneous.md),
  [TOML](docs/configuration/toml.md), [portals](docs/configuration/xdg-portals.md)
- Windows: [layouts](docs/window-management/layouts.md), [rules](docs/window-management/rules.md),
  [overview](docs/window-management/overview.md), [scratchpads](docs/window-management/scratchpad.md)
- Looks: [animations](docs/visuals/animations.md), [effects](docs/visuals/effects.md),
  [theming](docs/visuals/theming.md), [status bars](docs/visuals/status-bar.md)
- [Key bindings](docs/bindings/keys.md) · [Mouse & gestures](docs/bindings/mouse-gestures.md) · [IPC](docs/ipc.md)

## License

GPL-3.0-or-later. See [LICENSE](LICENSE), which also credits the projects s9wm builds on
(dwl, dwm, tinywl, sway). Built with [wlroots](https://gitlab.freedesktop.org/wlroots/wlroots)
and [scenefx](https://github.com/wlrfx/scenefx).
