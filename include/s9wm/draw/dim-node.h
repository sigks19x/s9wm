#ifndef S9WM_DRAW_DIM_NODE_H
#define S9WM_DRAW_DIM_NODE_H

#include <cairo.h>
#include <stdbool.h>
#include <stdint.h>
#include <wlr/types/wlr_buffer.h>

#if defined(__has_include) && __has_include(<scenefx/types/wlr_scene.h>)
#include <scenefx/types/wlr_scene.h>
#else
#include <wlr/types/wlr_scene.h>
#endif

struct s9wm_dim_buffer {
	struct wlr_buffer base;
	cairo_surface_t *surface;
};

typedef struct S9wmDimNode {
	struct wlr_scene_buffer *scene_buffer;
	struct s9wm_dim_buffer *buffer;
	float color[4];
} S9wmDimNode;

S9wmDimNode *s9wm_dim_node_create(struct wlr_scene_tree *parent,
									const float color[4]);
void s9wm_dim_node_destroy(S9wmDimNode *node);

void s9wm_dim_node_set_color(S9wmDimNode *node, const float color[4]);
void s9wm_dim_node_set_radius(S9wmDimNode *node, int32_t radius);
void s9wm_dim_node_set_box(S9wmDimNode *node, int32_t x, int32_t y,
							int32_t width, int32_t height);
void s9wm_dim_node_set_enabled(S9wmDimNode *node, bool enabled);

#endif
