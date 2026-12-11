---
title: Miscellaneous
description: Advanced settings for XWayland, focus behavior, and system integration.
---

## System & Hardware

| Setting | Default | Description |
| :--- | :--- | :--- |
| `xwayland_persistence` | `1` | Keep XWayland running even when no X11 apps are open (reduces startup lag). |
| `xwayland_ignore_scale` | `0` | DIsable global scale for xwayland.|
| `sync_obj_enable` | `1` | Enable `drm_syncobj` timeline support (helps with gaming stutter/lag). **Requires restart.** |
| `allow_lock_transparent` | `0` | Allow the lock screen to be transparent. |
| `allow_shortcuts_inhibit` | `1` | Allow shortcuts to be inhibited by clients. |
| `auto_reload_config` | `1` | Watch the main config file and every `source`/`source_optional` file, then reload immediately after any of them changes. |

## Focus & Input

| Setting | Default | Description |
| :--- | :--- | :--- |
| `focus_on_activate` | `1` | Automatically focus windows when they request activation. |
| `sloppy_focus` | `1` | Focus follows the mouse cursor. |
| `warp_cursor` | `1` | Warp the cursor to the center of the window when focus changes via keyboard. |
| `cursor_hide_timeout` | `0` | Hide the cursor after `N` seconds of inactivity (`0` to disable). |
| `pointer_coalesce_ms` | `1` | Run hit testing, hover/focus and `wl_pointer` motion at most once per `N` ms (`0` = every event). Cursor movement and relative motion for games stay per event; pending motion is flushed before clicks, scrolls and keys. Cuts CPU with 4k/8k Hz mice. Range 0-16. |
| `cursor_hide_on_keypress` | `0` | Hide the cursor on keypress. |
| `drag_tile_to_tile` | `0` | Allow dragging a tiled window onto another to swap their positions. |
| `drag_tile_small` | `1` | Allow dragging a tiled window temporarily to small size.|
| `drag_corner` | `3` | Corner for drag-to-tile detection (0: none, 1–3: corners, 4: auto-detect). |
| `drag_warp_cursor` | `1` | Warp cursor when dragging windows to tile. |
| `axis_bind_apply_timeout` | `100` | Timeout (ms) for detecting consecutive scroll events for axis bindings. |
| `disable_middle_paste` | `0` | Disable middle-click paste by turning off the whole primary selection. Only affects Wayland apps; X11 apps are unaffected. Restart apps after re-enabling. |

## Multi-Monitor & Tags

| Setting | Default | Description |
| :--- | :--- | :--- |
| `focus_cross_monitor` | `0` | Allow directional focus to cross monitor boundaries. |
| `focus_direction_only_zone_overlap` | `1` | When enabled, directional focus only selects windows that overlap the current window on the perpendicular axis (y for left/right, x for up/down); returns nothing if none qualify. |
| `exchange_cross_monitor` | `0` | Allow the `exchange_client` and `move_client` dispatchers to reach across monitor boundaries. With `exchange_client` the two windows swap monitors; with `move_client` the window moves onto the monitor holding the neighbor (or lying in the move direction when there is none) and is inserted in front of or behind that neighbor instead of swapping with it. While disabled, both dispatchers keep the windows on the current monitor. |
| `focus_cross_tag` | `0` | Allow directional focus to cross into other tags. |
| `view_current_to_back` | `0` | Toggling the current tag switches back to the previously viewed tag. |
| `scratchpad_cross_monitor` | `0` | Share the scratchpad pool across all monitors. |
| `single_scratchpad` | `1` | Only allow one scratchpad (named or standard) to be visible at a time. |
| `tag_num` | `9` | Number of tags/workspaces (1–31). On config reload, clients on tags beyond this count are moved to the last tag. |
| `tag_gather` | `0` | When `1`, occupied tags are compacted to consecutive tags starting at 1, eliminating gaps. For example, with windows on tags 1, 3 and 9, they move to 1, 2 and 3, and the current view follows. |

## Window Behavior

| Setting | Default | Description |
| :--- | :--- | :--- |
| `enable_floating_snap` | `0` | Snap floating windows to edges or other windows. |
| `snap_distance` | `30` | Max distance (pixels) to trigger floating snap. |
| `float_full_to_top` | `0` | Let fullscreen, floating and layer-shell `top` windows share one layer so they can cover each other; which one ends up on top depends on which was opened or raised last. When `0`, they are split into separate layers instead: floating windows below, fullscreen windows above layer-shell `top` windows. |
| `no_border_when_single` | `0` | Remove window borders when only one window is visible on the tag. |
| `smart_gaps` | `0` | Disable gaps when only one window is present. |
| `idle_inhibit_ignore_visible` | `0` | Allow invisible clients (e.g., background audio players) to inhibit idle. |
| `idle_inhibit_when_fullscreen` | `0` | Keep idle inhibited while a fullscreen window is focused. |
| `tag_carousel` | `0` | Enable tag carousel (cycling through tags). |
| `enable_border_resize` | `1` | Change the cursor when hovering a window border and start an interactive resize with a plain left click, like sway. Floating windows expose every edge; tiled windows only expose edges shared with a neighbor. |
| `border_resize_size` | `10` | Thickness in pixels of the resize grab strip measured inward from a window's edge (`0` uses the window border width). Set it larger for an easier-to-hit grip, which also works for borderless windows. |

## Config errors

When the config file contains errors, s9wm shows a `s9nag` bar at the top of
the focused output.

- **Close** dismisses the bar.
- **Edit** opens the first reported error in your editor at the reported line.

The editor is taken from `$EDITOR`, then `$VISUAL`, then `vi`; terminal editors
open in `$TERMINAL`.

## Game mode

While a game has focus, s9wm suspends blur, shadows and animations, draws every window opaque, delivers every pointer event (no `pointer_coalesce_ms` batching), keeps the screen from idling, and caps the other monitors at `gamemode_bg_fps`. Your config values are not touched: a reload or `setoption` during game mode is remembered and applied when it ends. The monitor under the cursor is never capped.

It turns on by itself when the focused window:

- declares itself a game (content-type-v1, used by Proton and SDL),
- has an app id matching `gamemode_apps`, or
- is fullscreen, if `gamemode_auto=1`.

| Option | Default | Description |
| --- | --- | --- |
| `gamemode_auto` | `1` | Turn game mode on for any focused fullscreen window. |
| `gamemode_apps` | empty | Regex of app ids that always get game mode, e.g. `^(steam_app_.*\|gamescope\|cs2)$`. |
| `gamemode_bg_fps` | `30` | Frame cap for the monitors the game isn't on; `0` leaves them uncapped. |
| `gamemode_vrr` | `0` | Adaptive sync (FreeSync / G-Sync) on the game's monitor while game mode is on, for a fullscreen game. Off by default: some VA panels flicker with VRR at low frame rates. |

Control it with `s9msg dispatch gamemode,1` (force on), `gamemode,0` (force off), `gamemode,toggle`, or `gamemode,auto` (follow the triggers again); `s9msg get gamemode` reports the state. Kusanagi's game mode drives this when it runs on s9wm.

## Frame pacing

By default a compositor draws right after the previous vblank, so what you see (the cursor included) is about one refresh old when it reaches the screen. s9wm draws each frame as late as it safely can instead: the time a frame needs is learned while it runs, tightened slowly while frames make their vblank, and backed off at once when one misses (a miss costs that one frame the latency that not deferring always costs). Frames that only move the hardware cursor need almost no time, so the cursor gains the most. Pacing is never used for tearing frames or while adaptive sync is on.

| Option | Default | Description |
| --- | --- | --- |
| `render_delay` | `auto` | `auto` learns the budget; `0` turns pacing off; `N` reserves a fixed N ms for drawing a frame. |
| `hidden_render_fps` | `15` | Frame rate for hidden windows with the `force_render` rule; they get it on their own, without the monitors redrawing. `0` gives them every monitor frame, as before. |
| `realtime` | `1` | Run s9wm's main thread at real-time CPU priority, so frames and the cursor stay on time while a game or a build loads every core. Programs s9wm starts run at normal priority. Needs a real-time limit for your user (`ulimit -r` above 0, as most distros set); otherwise s9wm runs at nice -10 if allowed. `s9msg get stats` shows which one it got. Read at startup. |
| `vrr_cursor_min_fps` | `30` | With adaptive sync on and a fullscreen window, moving the mouse doesn't make the screen refresh on its own (which breaks the game's VRR rhythm and can flicker); the cursor moves with the game's next frame, and on its own only when the game draws slower than this. `0` moves it right away as before. |

For apps, the window rule `max_render_time` does the same as `render_delay`: the app is asked for its next frame just early enough to have it ready for s9wm's next one.

`s9msg get stats` reports, per monitor: frames rendered, cursor-only, skipped, deferred, missed deadlines, direct scanout and tearing frames, CPU time per frame, the learned budgets, and whether the driver takes tearing flips (tested once per monitor instead of on every frame). `s9msg get stats-reset` reports and starts over.

`s9msg get scanout` says, per monitor, whether the last frame went straight from the fullscreen window to the screen (direct scanout, no compositing) and whether it tore, and when not, what's in the way: no fullscreen window, a software cursor or a screen capture, an ICC profile, an overlay surface or window on top, window opacity, or a game rendering at another size than the monitor. For tearing: `allow_tearing`, focus on another monitor, a window that isn't fullscreen or doesn't ask for tearing, a window rule, VRR, or a driver that refuses async flips.
