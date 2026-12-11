#ifndef __S9WM_RENDER_CURSOR_PLANE_H__
#define __S9WM_RENDER_CURSOR_PLANE_H__ 1

#include <wlr/types/wlr_output.h>

/*
 * Hardware cursor on GPUs whose cursor plane only scans out LINEAR buffers
 * while the renderer can't draw into LINEAR (NVIDIA). Without this wlroots
 * falls back to a software cursor, so every pointer move re-renders the
 * output (blur included) at full refresh rate.
 *
 * wlroots still draws the cursor image on the GPU; s9wm copies the pixels
 * into a CPU-mapped LINEAR buffer for the cursor plane. That copy only runs
 * when the cursor image changes; moving the cursor is a plane move.
 *
 * Call after wlr_output_init_render(). No-op on outputs that already get a
 * hardware cursor. S9WM_SOFTWARE_CURSOR=1 disables it.
 */
void cursor_plane_setup(struct wlr_output *output);

/*
 * wlr_cursor_set_xcursor(), plus: on outputs using the CPU upload, cursor
 * images set by name are cached, so switching between shapes (text, pointer,
 * resize edges) doesn't read back and re-upload the image each time.
 */
struct wlr_cursor;
struct wlr_xcursor_manager;
void cursor_plane_set_xcursor(struct wlr_cursor *cursor,
							  struct wlr_xcursor_manager *manager,
							  const char *name);
/* Drop cached images, e.g. after the cursor theme or size changed. */
void cursor_plane_invalidate(void);

#endif
