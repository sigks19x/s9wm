#ifndef __S9WM_MANAGE_GAMEMODE_H__
#define __S9WM_MANAGE_GAMEMODE_H__ 1

#include <stdbool.h>
#include <stdint.h>

/*
 * Game mode. While a game has focus s9wm:
 *  - suspends blur, shadows and animations, and draws every window opaque
 *    (your config values are kept and come back exactly, reloads included),
 *  - delivers every pointer event (no motion coalescing),
 *  - caps the other monitors, and the apps on them, at gamemode_bg_fps,
 *  - keeps the screen from idling.
 *
 * It turns on by itself when the focused window is fullscreen
 * (gamemode_auto=1), declares itself a game (content-type-v1: Proton, SDL),
 * or its app id matches gamemode_apps. `s9msg dispatch gamemode,1|0|-1`
 * forces it on, off or toggles; `gamemode,auto` hands it back.
 */
#include "s9wm/common/types.h"

void gamemode_init(void);
/* Re-evaluate triggers; cheap, called on every status change. */
void gamemode_update(void);
/* After the config was re-read or an option set: keep effects suspended. */
void gamemode_config_changed(bool full_reload);

bool gamemode_active(void);
/* Effects (blur, shadows, animations, translucency) are suspended. */
bool gamemode_effects_off(void);
/* handle_output_frame: false means skip this frame on m (throttled). */
bool gamemode_frame_allowed(Monitor *m);
/* JSON-ish state for IPC. */
const char *gamemode_reason(void);
const char *gamemode_app_id(void);
int32_t gamemode_override(void); /* -1 auto, 0 forced off, 1 forced on */
int32_t gamemode_dispatch(int32_t mode); /* 1 on, 0 off, -1 toggle, 2 auto */
void gamemode_monitor_destroyed(Monitor *m);

#endif
