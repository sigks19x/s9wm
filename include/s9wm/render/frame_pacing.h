#ifndef __S9WM_RENDER_FRAME_PACING_H__
#define __S9WM_RENDER_FRAME_PACING_H__ 1

#include "s9wm/common/types.h"
#include <cjson/cJSON.h>
#include <stdbool.h>
#include <stdint.h>

struct wlr_scene_output_state_options;
struct wlr_output_state;

/*
 * Frame pacing and frame statistics.
 *
 * By default a frame is drawn right after the previous vblank, so what
 * reaches the screen (the cursor included) is about one refresh old. With
 * render_delay the frame is drawn as late as it safely can be: the budget
 * is learned from the measured CPU and GPU time of recent frames, and grows
 * by itself when a deadline is missed. Cursor-only frames, which draw
 * nothing, get a much smaller budget, so the cursor gains the most.
 *
 * It is never used for tearing frames or while adaptive sync is on.
 */

enum frame_kind {
	FRAME_RENDERED,
	FRAME_CURSOR_ONLY,
};

void frame_pacing_attach(Monitor *m);
void frame_pacing_detach(Monitor *m);

/* Called first thing in the frame handler. True: the frame was deferred and
 * the handler must return; it is called again at the right time. */
bool frame_pacing_defer(Monitor *m);

/* Around wlr_scene_output_build_state + commit. */
void frame_pacing_begin_render(Monitor *m,
							   struct wlr_scene_output_state_options *opts);
void frame_pacing_end(Monitor *m, enum frame_kind kind, bool committed,
					  bool scanout, bool tearing);
void frame_pacing_skipped(Monitor *m);

/* Tearing support is tested once per output and then remembered, instead of
 * a DRM test commit on every frame. */
int frame_pacing_tearing_known(Monitor *m); /* -1 unknown, 0 no, 1 yes */
void frame_pacing_tearing_result(Monitor *m, bool works);

/* When s9wm will draw its next frame after the one being committed now, in
 * CLOCK_MONOTONIC ns; 0 if not known (no timing yet, VRR, tearing). */
int64_t frame_pacing_next_render_ns(Monitor *m);

cJSON *frame_pacing_stats_json(Monitor *m);
void frame_pacing_stats_reset(void);

#endif
