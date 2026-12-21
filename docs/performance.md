---
title: Performance & gaming
description: What s9wm does to keep frames on time, and how to tune it for high refresh rates, fast mice and games.
---

s9wm is tuned for high refresh rates (it's developed on a 310 Hz and a 165 Hz monitor), 8 kHz
mice and NVIDIA GPUs. Most of this works without any configuration; this page explains what
happens and which knobs exist.

## Out of the box

| What | Why it matters |
|---|---|
| **Hardware cursor on NVIDIA** | NVIDIA's cursor plane only accepts LINEAR buffers, which the GPU can't render into, so wlroots normally falls back to a software cursor and redraws the screen for every mouse move. s9wm copies the cursor image into the plane from the CPU, so the cursor is a plane move. `S9WM_SOFTWARE_CURSOR=1` turns this off. Check the session log for `cursor plane: CPU upload`. |
| **Cursor-only frames skip rendering** | When only the cursor moved, nothing is drawn. |
| **Pointer coalescing** | With 4k/8k Hz mice, hit testing, hover/focus and `wl_pointer` motion run at most once per `pointer_coalesce_ms` (1 ms). Cursor movement and relative motion for games stay per event, and pending motion is flushed before clicks, scrolls and keys. |
| **Frame pacing** | s9wm learns how long a frame takes and draws as late as it safely can before vblank, so the image (and especially the cursor) is fresher when it reaches the screen. `render_delay=0` turns it off. |
| **Real-time priority** | The main thread runs `SCHED_RR`; apps it starts run at normal priority. Needs `ulimit -r` above 0 (most distros set it); otherwise s9wm falls back to nice -10. |
| **No idle wakeups** | Timers re-arm only when something happens, so an idle desktop costs nothing. |
| **Throttled drag resizing** | While you drag-resize a slow app, s9wm waits for it to draw the last size (up to 200 ms) before sending the next one. |
| **Cheap hidden windows** | Windows with the `force_render` rule (a stream preview, a video) keep drawing at `hidden_render_fps` (15) on their own timer when they're on another tag, without redrawing your monitors. |

## Game mode

Game mode turns on when the focused window declares itself a game (content-type, used by
Proton and SDL), matches `gamemode_apps`, or is fullscreen (`gamemode_auto=1`). While it's on,
s9wm:

- pauses blur, shadows and animations and draws windows opaque,
- delivers every pointer event (no coalescing),
- keeps the screen from idling,
- caps the other monitors at `gamemode_bg_fps` (30); the monitor under the cursor is never capped,
- with `gamemode_vrr=1`, turns on adaptive sync for the game's monitor while the game is fullscreen.

When it ends, every value comes back exactly as your config has it, including changes made by a
reload or `setoption` in the meantime. Control it by hand with
`s9msg dispatch gamemode,toggle|1|0|auto`, or from Kusanagi (`kusanagi msg gamemode toggle`, or the game bar on Super+Shift+G).
Details: [Game mode options](configuration/miscellaneous.md#game-mode).

## Per-game window rules

```ini
# Render at 1080p and scale up to the monitor (a 1440p or 4K screen); the mouse is mapped back exactly.
window_rule=game_resolution:1920x1080,app_id:steam_app_.*

# Sharp pixels instead of smooth scaling, for pixel art or whole-number scales.
window_rule=game_resolution:1280x720,game_filter:nearest,app_id:^my-pixel-game$

# Ask the game for its frame 4 ms before s9wm draws, instead of right after the last vblank.
window_rule=max_render_time:4,app_id:cs2

# Allow tearing for this game (with allow_tearing=1 or 2).
window_rule=force_tearing:1,app_id:cs2
```

See [window rules](window-management/rules.md) for every rule.

## VRR (FreeSync / G-Sync)

`gamemode_vrr=1` enables adaptive sync only on the game's monitor and only while it's
fullscreen, so the desktop never runs at a variable rate (some VA panels flicker at low
rates). Under VRR, moving the mouse would normally make the monitor refresh on its own and break
the game's rhythm; `vrr_cursor_min_fps=30` makes the cursor ride along with the game's next frame
instead, and move on its own only when the game drops below 30 fps.

## Measuring

```sh
s9msg get stats          # per monitor: frames, cursor-only, skipped, deferred, missed deadlines,
                         # CPU time per frame, learned budgets, scheduling mode
s9msg get stats-reset    # the same, then start counting again
s9msg get scanout        # is the fullscreen window going straight to the screen? if not, why not?
```

`get scanout` names what blocks direct scanout (no fullscreen window, a software cursor, a screen
capture, an ICC profile, an overlay on top, window opacity, a game rendering at another size) and
what blocks tearing (`allow_tearing`, focus on another monitor, a rule, VRR, the driver).

### Baseline and smoke test

`meson test -C build` starts a private headless s9wm (two outputs, software renderer) and checks
that it starts, parses the shipped configs, maps and closes windows on the right tags, switches tags,
keeps the session locked when the locker crashes (and lets a new locker take over), and exits
cleanly. It never touches a running session: own runtime dir, HOME and IPC socket.

Idle reference, same setup (two 1920×1080 headless outputs, pixman, no clients, animations off),
10 s after start: **0 CPU ticks** over 10 s, about **68 MB** anonymous memory (mostly the two
outputs' frame buffers). A change that makes an idle s9wm wake up or grow is a regression.

## Streaming

Create a headless monitor of any size for Sunshine, VNC or a capture:

```sh
s9msg dispatch create_virtual_output,stream,2560x1440@120
s9msg dispatch destroy_virtual_output,stream
```

See [monitors](configuration/monitors.md).

## All the options

| Option | Default | |
|---|---|---|
| `pointer_coalesce_ms` | `1` | Hit-test/hover/motion batching window, 0–16 ms |
| `render_delay` | `auto` | Frame pacing: `auto`, `0` (off) or a fixed ms budget |
| `realtime` | `1` | Real-time priority for the main thread (read at startup) |
| `hidden_render_fps` | `15` | Frame rate for hidden `force_render` windows |
| `vrr_cursor_min_fps` | `30` | Under VRR, the cursor waits for the game's frame down to this rate |
| `gamemode_auto` | `1` | Game mode for any focused fullscreen window |
| `gamemode_apps` | empty | Regex of app ids that always get game mode |
| `gamemode_bg_fps` | `30` | Cap for the other monitors during game mode |
| `gamemode_vrr` | `0` | Adaptive sync on the game's monitor during game mode |
| `allow_tearing` | `0` | `0` off, `1` on, `2` fullscreen only |
