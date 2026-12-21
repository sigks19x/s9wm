#include "s9wm/render/frame_pacing.h"
#include "s9wm/manage/gamemode.h"
#include "s9wm/manage/monitor.h"
#include "s9wm/render/cursor_plane.h"
#include "s9wm/animation/client.h"
#include "s9wm/animation/common.h"
#include "s9wm/animation/layer.h"
#include "s9wm/common/log.h"
#include "s9wm/common/server.h"
#include "s9wm/common/util.h"
#include "s9wm/dispatch/bind.h"
#include "s9wm/ext-protocol/ext-workspace.h"
#include "s9wm/ext-protocol/foreign-toplevel.h"
#include "s9wm/ext-protocol/hdr.h"
#include "s9wm/ext-protocol/tearing.h"
#include "s9wm/ext-protocol/text-input.h"
#include "s9wm/ext-protocol/xdg-output.h"
#include "s9wm/ipc/ipc.h"
#include "s9wm/layout/arrange.h"
#include "s9wm/layout/dwindle.h"
#include "s9wm/layout/layout.h"
#include "s9wm/layout/scroll.h"
#include "s9wm/manage/client.h"
#include "s9wm/manage/layer.h"
#include "s9wm/manage/misc.h"
#include "s9wm/manage/xwayland_primary.h"
#include <fcntl.h>
#include <scenefx/render/fx_renderer/fx_renderer.h>
#include <scenefx/types/wlr_scene.h>
#include <unistd.h>
#include <wlr/backend.h>
#include <wlr/backend/headless.h>
#include <wlr/backend/session.h>
#include <wlr/backend/wayland.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_drm_lease_v1.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_output_management_v1.h>
#include <wlr/types/wlr_output_power_management_v1.h>
#include <wlr/types/wlr_session_lock_v1.h>
#include <wlr/types/wlr_single_pixel_buffer_v1.h>
#include <wlr/types/wlr_switch.h>

bool is_special_active(const Monitor *m) {
	return m && !m->isoverview && (m->tagset[m->seltags] & TAG0_MASK);
}

uint32_t get_mon_curtag(const Monitor *m) {
	if (!m || !m->pertag)
		return 0;
	// special workspace uses slot 0; all-tags is an ordinary multi-tag view
	// and follows its first tag
	if (is_special_active(m))
		return 0;
	return m->pertag->curtag ? m->pertag->curtag : 1;
}

// true if m still has a live (not minimized/destroyed) special window
bool special_has_clients(const Monitor *m) {
	Client *c;
	if (!m)
		return false;
	wl_list_for_each(c, &server.clients, link) {
		if (c->mon == m && !c->iskilling && !c->isminimized &&
			(c->tags & TAG0_MASK)) {
			return true;
		}
	}
	return false;
}

uint32_t get_monitor_active_tagset(const Monitor *m) {
	if (!m)
		return 0;
	if (is_special_active(m) && m->pertag) {
		uint32_t prev_set = m->tagset[m->seltags ^ 1] & TAGMASK;
		return prev_set ? prev_set
						: (m->pertag->prevtag ? (1U << (m->pertag->prevtag - 1))
											  : 1);
	}
	return m->tagset[m->seltags];
}

Monitor *monitor_from_direction(enum wlr_direction dir) {
	struct wlr_output *next;
	if (!wlr_output_layout_get(server.output_layout,
							   server.selected_monitor->wlr_output))
		return server.selected_monitor;
	if ((next = wlr_output_layout_adjacent_output(
			 server.output_layout, 1 << dir,
			 server.selected_monitor->wlr_output, server.selected_monitor->m.x,
			 server.selected_monitor->m.y)))
		return next->data;
	if ((next = wlr_output_layout_farthest_output(
			 server.output_layout,
			 dir ^ (WLR_DIRECTION_LEFT | WLR_DIRECTION_RIGHT |
					WLR_DIRECTION_UP | WLR_DIRECTION_DOWN),
			 server.selected_monitor->wlr_output, server.selected_monitor->m.x,
			 server.selected_monitor->m.y)))
		return next->data;
	return server.selected_monitor;
}

Monitor *monitor_from_cycle(int32_t dir) {
	if (!server.selected_monitor)
		return NULL;

	Monitor *m = server.selected_monitor;
	int32_t nmons = wl_list_length(&server.monitors);

	for (int32_t i = 0; i < nmons; i++) {
		if (dir == MON_NEXT)
			m = wl_container_of(m->link.next, m, link);
		else
			m = wl_container_of(m->link.prev, m, link);
		if (m != server.selected_monitor && m->wlr_output->enabled)
			return m;
	}
	return NULL;
}

bool is_scroller_layout(Monitor *m) {
	if (m->pertag->ltidxs[get_mon_curtag(m)]->id == SCROLLER)
		return true;

	if (m->pertag->ltidxs[get_mon_curtag(m)]->id == VERTICAL_SCROLLER)
		return true;

	return false;
}

bool is_monocle_layout(Monitor *m) {
	if (m->pertag->ltidxs[get_mon_curtag(m)]->id == MONOCLE)
		return true;

	return false;
}

bool is_centertile_layout(Monitor *m) {
	if (m->pertag->ltidxs[get_mon_curtag(m)]->id == CENTER_TILE)
		return true;

	return false;
}

bool is_overcircle_mode(const Monitor *m) {
	return m && m->isoverview && m->ov_tab_layout && !m->is_jump_mode &&
		   !m->ov_normal_mode;
}

void special_sync_top_layer(bool special_active) {
	if (special_active) {
		wlr_scene_node_reparent(&server.layers[LyrTop]->node,
								server.layers_wrap[LyrSpecialTop]);
	} else {
		wlr_scene_node_reparent(&server.layers[LyrTop]->node,
								server.layers_wrap[LyrTop]);
	}
}

// sync the special overlay dim layer to the monitor and view state
void special_update_dim(Monitor *m) {
	if (!m || !m->special_dim_rect)
		return;
	wlr_scene_rect_set_size(m->special_dim_rect, m->m.width, m->m.height);
	wlr_scene_node_set_position(&m->special_dim_rect->node, m->m.x, m->m.y);
	if (is_special_active(m)) {
		wlr_scene_rect_set_color(
			m->special_dim_rect,
			(float[4]){0.0f, 0.0f, 0.0f, config.special_dim});
		wlr_scene_node_set_enabled(&m->special_dim_rect->node, true);
	} else {
		wlr_scene_node_set_enabled(&m->special_dim_rect->node, false);
	}
}

uint32_t get_tag_status(uint32_t tag, Monitor *m) {
	Client *c = NULL;
	uint32_t status = 0;
	wl_list_for_each(c, &server.clients, link) {
		if (c->mon == m && c->tags & 1 << (tag - 1) & TAGMASK) {
			if (c->isurgent) {
				status = 2;
				break;
			}
			status = 1;
		}
	}
	return status;
}

uint32_t get_tags_first_tag_num(uint32_t source_tags) {
	uint32_t i, tag;
	tag = 0;

	if (!source_tags) {
		return 0;
	}

	if (source_tags & TAG0_MASK) {
		return 0;
	}

	for (i = 0; !(tag & 1) && source_tags != 0 && i < (uint32_t)config.tag_num;
		 i++) {
		tag = source_tags >> i;
	}

	if (i == 1) {
		return 1;
	} else if (i >= (uint32_t)config.tag_num) {
		return config.tag_num;
	} else {
		return i;
	}
}

// Gets the tagmask of the first tag in tags.
uint32_t get_tags_first_tag(uint32_t source_tags) {
	uint32_t i, tag;
	tag = 0;

	if (!source_tags) {
		return is_special_active(server.selected_monitor)
				   ? TAG0_MASK
				   : (server.selected_monitor
						  ? (1
							 << (server.selected_monitor->pertag->curtag
									 ? server.selected_monitor->pertag->curtag -
										   1
									 : 0))
						  : 1);
	}

	if (source_tags & TAG0_MASK) {
		return TAG0_MASK;
	}

	for (i = 0; !(tag & 1) && source_tags != 0 && i < (uint32_t)config.tag_num;
		 i++) {
		tag = source_tags >> i;
	}

	if (i == 1) {
		return 1;
	} else if (i >= (uint32_t)config.tag_num) {
		return 1 << (config.tag_num - 1);
	} else {
		return 1 << (i - 1);
	}
}

Monitor *monitor_at_point(double x, double y) {
	struct wlr_output *o =
		wlr_output_layout_output_at(server.output_layout, x, y);
	return o ? o->data : NULL;
}

Monitor *get_monitor_nearest_to(int32_t lx, int32_t ly) {
	double closest_x, closest_y;
	wlr_output_layout_closest_point(server.output_layout, NULL, lx, ly,
									&closest_x, &closest_y);

	return output_from_wlr_output(wlr_output_layout_output_at(
		server.output_layout, closest_x, closest_y));
}

bool match_monitor_spec(char *spec, Monitor *m) {
	if (!spec || !m)
		return false;

	// if the spec does not contain a colon, treat it as a match on the monitor
	// name
	if (strchr(spec, ':') == NULL) {
		return regex_match(spec, m->wlr_output->name);
	}

	char *spec_copy = strdup(spec);
	if (!spec_copy)
		return false;

	char *name_rule = NULL;
	char *make_rule = NULL;
	char *model_rule = NULL;
	char *serial_rule = NULL;

	char *token = strtok(spec_copy, "&&");
	while (token) {
		char *colon = strchr(token, ':');
		if (colon) {
			*colon = '\0';
			char *key = token;
			char *value = colon + 1;

			if (strcmp(key, "name") == 0)
				name_rule = strdup(value);
			else if (strcmp(key, "make") == 0)
				make_rule = strdup(value);
			else if (strcmp(key, "model") == 0)
				model_rule = strdup(value);
			else if (strcmp(key, "serial") == 0)
				serial_rule = strdup(value);
		}
		token = strtok(NULL, "&&");
	}

	bool match = true;

	if (name_rule) {
		if (!regex_match(name_rule, m->wlr_output->name))
			match = false;
	}
	if (make_rule) {
		if (!m->wlr_output->make || strcmp(make_rule, m->wlr_output->make) != 0)
			match = false;
	}
	if (model_rule) {
		if (!m->wlr_output->model ||
			strcmp(model_rule, m->wlr_output->model) != 0)
			match = false;
	}
	if (serial_rule) {
		if (!m->wlr_output->serial ||
			strcmp(serial_rule, m->wlr_output->serial) != 0)
			match = false;
	}

	free(spec_copy);
	free(name_rule);
	free(make_rule);
	free(model_rule);
	free(serial_rule);

	return match;
}

Monitor *device_target_monitor(struct wlr_input_device *device) {
	ConfigDeviceRule *rule = find_device_rule(device);
	if (rule && rule->monitor[0]) {
		Monitor *m = NULL;
		wl_list_for_each(m, &server.monitors, link) {
			if (match_monitor_spec(rule->monitor, m))
				return m;
		}
	}

	return server.selected_monitor;
}

bool blur_layer_on_wallpaper(uint32_t layer) {
	switch (layer) {
	case LyrBottom:
	case LyrTile:
	case LyrMaximize:
		return true;
	default:
		return false;
	}
}

/* True when the only reason to commit is a hardware cursor move/image change:
 * no scene damage, no gamma change, nobody forcing renders, and no visible
 * software cursor on this output. */
bool output_frame_is_cursor_only(struct wlr_scene_output *scene_output) {
	struct wlr_output *output = scene_output->output;
	if (!output->needs_frame || output->attach_render_locks > 0 ||
		output->software_cursor_locks > 0 ||
		scene_output->WLR_PRIVATE.gamma_lut_changed ||
		!pixman_region32_empty(
			&scene_output->WLR_PRIVATE.pending_commit_damage))
		return false;

	struct wlr_output_cursor *cursor;
	wl_list_for_each(cursor, &output->cursors, link) {
		if (cursor->enabled && cursor->visible && cursor->texture &&
			cursor != output->hardware_cursor)
			return false;
	}
	return true;
}

static int64_t mono_ns(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static int vrr_cursor_timer_fire(void *data) {
	Monitor *m = data;
	wlr_output_schedule_frame(m->wlr_output);
	return 0;
}

/* With adaptive sync on and a fullscreen window, a cursor-only commit makes
 * the screen refresh early and breaks the game's rhythm. Hold the cursor for
 * the game's next frame instead, and move it on its own only when the game
 * draws slower than vrr_cursor_min_fps. */
static bool vrr_cursor_hold(Monitor *m) {
	if (config.vrr_cursor_min_fps <= 0 ||
		m->wlr_output->adaptive_sync_status != WLR_OUTPUT_ADAPTIVE_SYNC_ENABLED)
		return false;
	bool fullscreen = false;
	Client *c;
	wl_list_for_each(c, &server.clients, link) {
		if (!c->iskilling && c->mon == m && c->isfullscreen && VISIBLEON(c, m)) {
			fullscreen = true;
			break;
		}
	}
	if (!fullscreen)
		return false;
	int64_t left = m->last_commit_ns +
				   1000000000LL / config.vrr_cursor_min_fps - mono_ns();
	if (left <= 0)
		return false;
	if (!m->vrr_cursor_timer)
		m->vrr_cursor_timer = wl_event_loop_add_timer(
			server.event_loop, vrr_cursor_timer_fire, m);
	if (!m->vrr_cursor_timer)
		return false;
	wl_event_source_timer_update(m->vrr_cursor_timer, (int)(left / 1000000) + 1);
	return true;
}

bool s9wm_scene_output_commit(struct wlr_scene_output *scene_output,
							   struct wlr_output_state *state) {
	struct wlr_output *wlr_output = scene_output->output;
	Monitor *m = wlr_output->data;
	bool committed = false;

	bool frame_allow_tearing = check_tearing_frame_allow(m);

	/*
	 * Output state changes such as mode/scale/transform must be committed even
	 * without a scene frame (needs_frame only reflects scene damage), otherwise
	 * wl_output events are not sent.
	 */
	bool state_changed =
		state->committed &
		(WLR_OUTPUT_STATE_MODE | WLR_OUTPUT_STATE_SCALE |
		 WLR_OUTPUT_STATE_TRANSFORM | WLR_OUTPUT_STATE_ENABLED |
		 WLR_OUTPUT_STATE_ADAPTIVE_SYNC_ENABLED |
		 WLR_OUTPUT_STATE_IMAGE_DESCRIPTION);
	if (!state_changed && !wlr_scene_output_needs_frame(scene_output))
		return true;

	/* Only the hardware cursor moved: commit the cursor plane without
	 * rendering a frame. Captures hold attach_render_locks (and software
	 * cursor locks when they embed the cursor), so they still get frames. */
	if (!state_changed && state->committed == 0 &&
		output_frame_is_cursor_only(scene_output)) {
		if (vrr_cursor_hold(m))
			return true;
		if (!wlr_output_commit_state(wlr_output, state)) {
			frame_pacing_end(m, FRAME_CURSOR_ONLY, false, false, false);
			return false;
		}
		m->last_commit_ns = mono_ns();
		frame_pacing_end(m, FRAME_CURSOR_ONLY, true, false, false);
		if (state == &m->pending) {
			wlr_output_state_finish(&m->pending);
			wlr_output_state_init(&m->pending);
		}
		return true;
	}

	// build the state, attaching the scene's Buffer to it
	bool has_img_desc =
		(state->committed & WLR_OUTPUT_STATE_IMAGE_DESCRIPTION) ||
		scene_output->output->image_description != NULL;
	struct wlr_scene_output_state_options opts = {0};
	if (m->icc_transform && !has_img_desc)
		opts.color_transform = m->icc_transform;
	frame_pacing_begin_render(m, &opts);
	if (!wlr_scene_output_build_state(scene_output, state, &opts)) {
		frame_pacing_end(m, FRAME_RENDERED, false, false, false);
		return false;
	}
	bool scanout = scene_output->WLR_PRIVATE.prev_scanout;

	state->tearing_page_flip = frame_allow_tearing;

	/* Whether the driver takes async flips is tested once per output and
	 * remembered, instead of a DRM test commit on every tearing frame. */
	if (state->tearing_page_flip) {
		int known = frame_pacing_tearing_known(m);
		if (known == 0) {
			state->tearing_page_flip = false;
		} else if (known < 0) {
			bool works = wlr_output_test_state(wlr_output, state);
			frame_pacing_tearing_result(m, works);
			if (!works)
				state->tearing_page_flip = false;
		}
	}

	// commit state
	committed = wlr_output_commit_state(wlr_output, state);
	if (!committed && state->tearing_page_flip) {
		/* rejected this time (e.g. a plane change with the flip): test
		 * again next frame, and present this one synced */
		frame_pacing_tearing_result(m, false);
		state->tearing_page_flip = false;
		committed = wlr_output_commit_state(wlr_output, state);
	}
	frame_pacing_end(m, FRAME_RENDERED, committed, scanout,
					 state->tearing_page_flip);
	if (committed) {
		m->last_commit_ns = mono_ns();
		m->last_scanout = scanout;
		m->last_tearing = state->tearing_page_flip;
	}

	if (committed) {
		if (state == &m->pending) {
			wlr_output_state_finish(&m->pending);
			wlr_output_state_init(&m->pending);
		}
	} else {
		s9wm_error(true, WLR_INFO, "Failed to commit output %s",
					m->wlr_output->name);
		return false;
	}

	return committed;
}

bool s9wm_output_commit(Monitor *m) {
	bool committed = wlr_output_commit_state(m->wlr_output, &m->pending);
	if (committed) {
		wlr_output_state_finish(&m->pending);
		wlr_output_state_init(&m->pending);
	} else {
		s9wm_error(true, WLR_ERROR, "Failed to commit frame");
	}
	return committed;
}

struct wlr_output_mode *get_nearest_output_mode(struct wlr_output *output,
												int32_t width, int32_t height,
												float refresh) {
	struct wlr_output_mode *mode, *nearest_mode = NULL;
	float min_diff = 99999.0f;

	wl_list_for_each(mode, &output->modes, link) {
		if (mode->width == width && mode->height == height) {
			float mode_refresh = mode->refresh / 1000.0f;
			float diff = fabsf(mode_refresh - refresh);

			if (diff < min_diff) {
				min_diff = diff;
				nearest_mode = mode;
			}
		}
	}

	return nearest_mode;
}

void enable_adaptive_sync(Monitor *m, struct wlr_output_state *state) {
	wlr_output_state_set_adaptive_sync_enabled(state, true);
	if (!wlr_output_test_state(m->wlr_output, state)) {
		wlr_output_state_set_adaptive_sync_enabled(state, false);
		s9wm_error(true, WLR_DEBUG,
					"failed to enable adaptive sync for output %s",
					m->wlr_output->name);
	} else {
		m->is_vrr_enabling = true;
		s9wm_error(true, WLR_INFO, "adaptive sync enabled for output %s",
					m->wlr_output->name);
	}
}

void disable_adaptive_sync(Monitor *m, struct wlr_output_state *state) {
	wlr_output_state_set_adaptive_sync_enabled(state, false);
	m->is_vrr_enabling = false;
}

bool monitor_matches_rule(Monitor *m, const ConfigMonitorRule *rule) {
	if (rule->name != NULL && !regex_match(rule->name, m->wlr_output->name))
		return false;
	if (rule->make != NULL && (m->wlr_output->make == NULL ||
							   strcmp(rule->make, m->wlr_output->make) != 0))
		return false;
	if (rule->model != NULL && (m->wlr_output->model == NULL ||
								strcmp(rule->model, m->wlr_output->model) != 0))
		return false;
	if (rule->serial != NULL &&
		(m->wlr_output->serial == NULL ||
		 strcmp(rule->serial, m->wlr_output->serial) != 0))
		return false;
	return true;
}

struct wlr_color_transform *monitor_load_icc_transform(const char *path) {
	int fd = open(path, O_RDONLY | O_NOCTTY | O_CLOEXEC);
	if (fd == -1) {
		s9wm_error(true, WLR_ERROR, "Failed to open ICC profile %s", path);
		return NULL;
	}

	struct stat info;
	if (fstat(fd, &info) == -1 || !S_ISREG(info.st_mode) || info.st_size <= 0) {
		close(fd);
		s9wm_error(true, WLR_ERROR, "Invalid ICC profile file %s", path);
		return NULL;
	}

	size_t size = (size_t)info.st_size;
	void *data = malloc(size);
	if (!data) {
		close(fd);
		return NULL;
	}

	size_t nread = 0;
	while (nread < size) {
		ssize_t r = read(fd, (char *)data + nread, size - nread);
		if ((r == -1 && errno != EINTR) || r == 0) {
			free(data);
			close(fd);
			s9wm_error(true, WLR_ERROR, "Failed to read ICC profile %s", path);
			return NULL;
		}
		if (r > 0)
			nread += (size_t)r;
	}
	close(fd);

	struct wlr_color_transform *tr =
		wlr_color_transform_init_linear_to_icc(data, size);
	free(data);
	if (!tr)
		s9wm_error(true, WLR_ERROR, "Failed to parse ICC profile %s", path);
	return tr;
}

/* Loads/updates the ICC transform of the output. */
void monitor_set_icc(Monitor *m, const char *path) {
	if (!path || !path[0]) {
		wlr_color_transform_unref(m->icc_transform);
		m->icc_transform = NULL;
		m->icc_path[0] = '\0';
		return;
	}
	if (m->icc_path[0] && strcmp(m->icc_path, path) == 0)
		return;

	wlr_color_transform_unref(m->icc_transform);
	m->icc_transform = NULL;
	m->icc_path[0] = '\0';

	struct wlr_color_transform *tr = monitor_load_icc_transform(path);
	if (!tr)
		return;
	m->icc_transform = tr;
	snprintf(m->icc_path, sizeof(m->icc_path), "%s", path);
}

/* Applies display parameters from the rule to wlr_output_state; returns whether
 * a custom mode was set. */
bool apply_rule_to_state(Monitor *m, const ConfigMonitorRule *rule,
						 struct wlr_output_state *state) {
	bool mode_set = false;
	m->vrr_global_enable = rule->vrr >= 0 ? rule->vrr : 0;
	m->hdr_enable = rule->hdr >= 0 ? rule->hdr : 0;
	m->prefer_disable = rule->disable >= 0 ? rule->disable : 0;
	m->hdr_min_lum = rule->hdr_min_lum;
	m->hdr_max_lum = rule->hdr_max_lum;
	m->hdr_max_avg_lum = rule->hdr_max_avg_lum;
	m->hdr_force = rule->hdr_force >= 0 ? rule->hdr_force : 0;
	monitor_set_icc(m, rule->icc);

	if (m->hdr_enable && m->icc_transform)
		s9wm_error(true, WLR_ERROR,
					"ICC profile ignored on output %s: HDR is enabled",
					m->wlr_output->name);

	if (rule->width > 0 && rule->height > 0 && rule->refresh > 0) {
		struct wlr_output_mode *internal_mode = NULL;
		if (!rule->custom)
			internal_mode = get_nearest_output_mode(
				m->wlr_output, rule->width, rule->height, rule->refresh);
		if (internal_mode) {
			wlr_output_state_set_mode(state, internal_mode);
			mode_set = true;
		} else if (rule->custom || wlr_output_is_headless(m->wlr_output)) {
			wlr_output_state_set_custom_mode(
				state, rule->width, rule->height,
				(int32_t)roundf(rule->refresh * 1000));
			mode_set = true;
		}
	}
	if (m->vrr_global_enable) {
		enable_adaptive_sync(m, state);
	} else {
		disable_adaptive_sync(m, state);
	}
	wlr_output_state_set_enabled(state, !m->prefer_disable);
	wlr_output_state_set_scale(state, rule->scale);
	wlr_output_state_set_transform(state, rule->rr);
	return mode_set;
}

void handle_new_output(struct wl_listener *listener, void *data) {
	struct wlr_output *wlr_output = data;
	const ConfigMonitorRule *r;
	uint32_t i;
	int32_t ji;
	Monitor *m = NULL;
	bool custom_monitor_mode = false;

	if (server.pending_headless_output_name != NULL &&
		wlr_output_is_headless(wlr_output)) {
		wlr_output_set_name(wlr_output, server.pending_headless_output_name);
	}
	/* a virtual output asked for at a given size and refresh */
	int32_t virt_w = 0, virt_h = 0, virt_mhz = 0;
	if (wlr_output_is_headless(wlr_output) && server.pending_headless_width > 0) {
		virt_w = server.pending_headless_width;
		virt_h = server.pending_headless_height;
		virt_mhz = server.pending_headless_refresh;
	}

	if (!wlr_output_init_render(wlr_output, server.allocator, server.renderer))
		return;
	cursor_plane_setup(wlr_output);

	if (wlr_output->non_desktop) {
		if (server.drm_lease_manager) {
			wlr_drm_lease_v1_manager_offer_output(server.drm_lease_manager,
												  wlr_output);
		}
		return;
	}

	struct wl_event_loop *loop = wl_display_get_event_loop(server.display);
	m = wlr_output->data = ecalloc(1, sizeof(*m));
	wlr_output_state_init(&m->pending);

	m->iscleanuping = false;
	m->skip_frame_timeout =
		wl_event_loop_add_timer(loop, monitor_skip_frame_timeout_callback, m);
	m->skiping_frame = false;
	m->resizing_count_pending = 0;
	m->resizing_count_current = 0;
	m->carousel_anim_dir = 0;
	m->vrr_global_enable = false;
	m->is_vrr_enabling = false;
	m->hdr_enable = false;
	m->prefer_disable = false;
	m->is_hdr_enabling = false;
	m->hdr_min_lum = 0.0f;
	m->hdr_max_lum = 0.0f;
	m->hdr_max_avg_lum = 0.0f;
	m->hdr_force = false;

	m->wlr_output = wlr_output;
	m->wlr_output->data = m;

	for (i = 0; i < LENGTH(m->layers); i++)
		wl_list_init(&m->layers[i]);

	m->gappih = config.gappih;
	m->gappiv = config.gappiv;
	m->gappoh = config.gappoh;
	m->gappov = config.gappov;
	m->special_gappih = config.special_gappih;
	m->special_gappiv = config.special_gappiv;
	m->special_gappoh = config.special_gappoh;
	m->special_gappov = config.special_gappov;
	m->isoverview = 0;
	m->sel = NULL;
	m->is_in_hotarea = 0;
	m->ov_normal_mode = 0;
	m->ov_tab_layout = 0;
	m->m.x = INT32_MAX;
	m->m.y = INT32_MAX;

	// Temporary pending state used to stage settings while matching rules.
	struct wlr_output_state pending;
	wlr_output_state_init(&pending);
	float scale = 1;
	enum wl_output_transform rr = WL_OUTPUT_TRANSFORM_NORMAL;
	wlr_output_state_set_scale(&pending, scale);
	wlr_output_state_set_transform(&pending, rr);
	wlr_output_state_set_enabled(&pending, true);

	/* The last matching rule wins, as on reload (reapply_monitor_rules), so a
	 * file sourced later overrides an earlier one in both cases. */
	for (ji = config.monitor_rules_count - 1; ji >= 0; ji--) {
		r = &config.monitor_rules[ji];

		if (monitor_matches_rule(m, r)) {
			m->m.x = r->x == INT32_MAX ? INT32_MAX : r->x;
			m->m.y = r->y == INT32_MAX ? INT32_MAX : r->y;

			if (apply_rule_to_state(m, r, &pending)) {
				custom_monitor_mode = true;
			}
			break; // Applies only the last matching rule.
		}
	}

	if (!custom_monitor_mode && virt_w > 0) {
		wlr_output_state_set_custom_mode(&pending, virt_w, virt_h, virt_mhz);
	} else if (!custom_monitor_mode) {
		struct wlr_output_mode *preferred_mode =
			wlr_output_preferred_mode(wlr_output);
		if (preferred_mode) {
			wlr_output_state_set_mode(&pending, preferred_mode);
		} else {
			struct wlr_output_state custom_test_mode;
			wlr_output_state_init(&custom_test_mode);
			wlr_output_state_set_custom_mode(&custom_test_mode, 1920, 1080,
											 60000);
			if (wlr_output_test_state(wlr_output, &custom_test_mode)) {
				wlr_output_state_set_custom_mode(&pending, 1920, 1080, 60000);
			}
			wlr_output_state_finish(&custom_test_mode);
		}
	}

	// ===================================================
	// Builds the final output state including HDR and commits it through the
	// scene.
	// ===================================================
	struct wlr_output_state state;
	wlr_output_state_init(&state);

	// Enable/disable
	if (pending.committed & WLR_OUTPUT_STATE_ENABLED)
		wlr_output_state_set_enabled(&state, pending.enabled);

	// Mode setting
	if (pending.committed & WLR_OUTPUT_STATE_MODE) {
		if (pending.mode_type == WLR_OUTPUT_STATE_MODE_FIXED) {
			wlr_output_state_set_mode(&state, pending.mode);
		} else if (pending.mode_type == WLR_OUTPUT_STATE_MODE_CUSTOM) {
			wlr_output_state_set_custom_mode(&state, pending.custom_mode.width,
											 pending.custom_mode.height,
											 pending.custom_mode.refresh);
		}
	} else {
		// Fallback: use the preferred mode.
		struct wlr_output_mode *pref = wlr_output_preferred_mode(wlr_output);
		if (pref)
			wlr_output_state_set_mode(&state, pref);
	}

	// Scale and transform
	if (pending.committed & WLR_OUTPUT_STATE_SCALE)
		wlr_output_state_set_scale(&state, pending.scale);
	if (pending.committed & WLR_OUTPUT_STATE_TRANSFORM)
		wlr_output_state_set_transform(&state, pending.transform);

	// Adaptive sync (VRR)
	if (pending.committed & WLR_OUTPUT_STATE_ADAPTIVE_SYNC_ENABLED)
		wlr_output_state_set_adaptive_sync_enabled(
			&state, pending.adaptive_sync_enabled);

	// HDR settings
	if (m->hdr_enable) {
		output_state_setup_hdr(m, false, &state);
	} else {
		output_enable_hdr(m, &state, false, false);
	}

	// Creates the scene_output if not created yet.
	m->scene_output = wlr_scene_output_create(server.scene, wlr_output);
	frame_pacing_attach(m);

	// Builds the final commit state through the scene (initializes the
	// swapchain).
	bool has_img_desc =
		(state.committed & WLR_OUTPUT_STATE_IMAGE_DESCRIPTION) ||
		wlr_output->image_description != NULL;
	struct wlr_scene_output_state_options opts = {
		.swapchain = NULL, // Lets the scene create it automatically.
		.color_transform = NULL,
	};
	if (m->icc_transform && !has_img_desc)
		opts.color_transform = m->icc_transform;

	wlr_scene_output_build_state(m->scene_output, &state, &opts);

	wlr_output_commit_state(wlr_output, &state);

	wlr_output_state_finish(&state);
	wlr_output_state_finish(&pending);

	// Adds it to the layout.
	struct wlr_output_layout_output *layout_output;
	if (m->m.x == INT32_MAX || m->m.y == INT32_MAX)
		layout_output =
			wlr_output_layout_add_auto(server.output_layout, wlr_output);
	else
		layout_output = wlr_output_layout_add(server.output_layout, wlr_output,
											  m->m.x, m->m.y);

	wlr_scene_output_layout_add_output(server.scene_layout, layout_output,
									   m->scene_output);

	// Gets the position and effective resolution from the layout, replacing the
	// INT32_MAX "auto placement" sentinel before the nodes below are created.
	wlr_output_layout_get_box(server.output_layout, wlr_output, &m->m);

	// Adds it to the global monitor list.
	wl_list_insert(&server.monitors, &m->link);

	// Initializes Pertag and related state.
	m->pertag = calloc(1, sizeof(Pertag));
	for (int i = 0; i < PERTAG_SLOTS; i++)
		m->pertag->scroller_state[i] = NULL;

	if (server.chvt_backup_tag &&
		regex_match(server.chvt_backup_monitor_name, m->wlr_output->name)) {
		m->tagset[0] = m->tagset[1] =
			(1 << (server.chvt_backup_tag - 1)) & TAGMASK;
		m->pertag->curtag = m->pertag->prevtag = server.chvt_backup_tag;
		server.chvt_backup_tag = 0;
		memset(server.chvt_backup_monitor_name, 0,
			   sizeof(server.chvt_backup_monitor_name));
	} else {
		m->tagset[0] = m->tagset[1] = 1;
		m->pertag->curtag = m->pertag->prevtag = 1;
	}

	for (i = 0; i <= config.tag_num; i++) {
		m->pertag->nmasters[i] = config.default_nmaster;
		m->pertag->mfacts[i] = config.default_mfact;
		m->pertag->ltidxs[i] = &layouts[0];
	}

	// Applies the tag rule.
	parse_tagrule(m);

	if (config.blur) {
		m->blur = wlr_scene_optimized_blur_create(&server.scene->tree, 0, 0);
		wlr_scene_node_set_position(&m->blur->node, m->m.x, m->m.y);
		wlr_scene_node_reparent(&m->blur->node, server.layers[LyrBlur]);
		wlr_scene_optimized_blur_set_size(m->blur, m->m.width, m->m.height);
	}

	m->special_dim_rect = wlr_scene_rect_create(
		server.layers[LyrSpecialDim], m->m.width, m->m.height,
		(float[4]){0.0f, 0.0f, 0.0f, config.special_dim});
	special_update_dim(m);

	// ext workspace group
	m->ext_group = wlr_ext_workspace_group_handle_v1_create(
		server.ext_workspace_manager, EXT_WORKSPACE_ENABLE_CAPS);
	wlr_ext_workspace_group_handle_v1_output_enter(m->ext_group, m->wlr_output);

	for (i = 1; i <= config.tag_num; i++) {
		add_workspace_by_tag(i, m);
	}

	handle_output_layout_change(NULL, NULL);

	// Sets up the listeners.
	LISTEN(&wlr_output->events.frame, &m->frame, handle_output_frame);
	LISTEN(&wlr_output->events.destroy, &m->destroy, handle_output_destroy);
	LISTEN(&wlr_output->events.request_state, &m->request_state,
		   handle_output_request_state);

	printstatus(IPC_WATCH_ARRANGGE);
}

void handle_output_destroy(struct wl_listener *listener, void *data) {
	Monitor *m = wl_container_of(listener, m, destroy);
	LayerSurface *l = NULL, *tmp = NULL;
	uint32_t i;

	m->iscleanuping = true;

	/* m->layers[i] are intentionally not unlinked */
	for (i = 0; i < LENGTH(m->layers); i++) {
		wl_list_for_each_safe(l, tmp, &m->layers[i], link)
			wlr_layer_surface_v1_destroy(l->layer_surface);
	}

	// clean ext-workspaces grouplab
	wlr_ext_workspace_group_handle_v1_output_leave(m->ext_group, m->wlr_output);
	wlr_ext_workspace_group_handle_v1_destroy(m->ext_group);
	cleanup_workspaces_by_monitor(m);

	wl_list_remove(&m->destroy.link);
	wl_list_remove(&m->frame.link);
	wl_list_remove(&m->link);
	gamemode_monitor_destroyed(m);
	wl_list_remove(&m->request_state.link);
	if (m->lock_surface)
		handle_session_lock_surface_destroy(&m->destroy_lock_surface, NULL);
	m->wlr_output->data = NULL;

	frame_pacing_detach(m);
	wlr_scene_output_destroy(m->scene_output);
	wlr_output_layout_remove(server.output_layout, m->wlr_output);

	monitor_close(m);
	if (m->blur) {
		wlr_scene_node_destroy(&m->blur->node);
		m->blur = NULL;
	}
	if (m->special_dim_rect) {
		wlr_scene_node_destroy(&m->special_dim_rect->node);
		m->special_dim_rect = NULL;
	}
	if (m->vrr_cursor_timer) {
		wl_event_source_remove(m->vrr_cursor_timer);
		m->vrr_cursor_timer = NULL;
	}
	if (m->skip_frame_timeout) {
		monitor_stop_skip_frame_timer(m);
		wl_event_source_remove(m->skip_frame_timeout);
		m->skip_frame_timeout = NULL;
	}
	m->wlr_output->data = NULL;

	cleanup_monitor_dwindle(m);
	cleanup_monitor_scroller(m);

	wlr_color_transform_unref(m->icc_transform);
	m->icc_transform = NULL;
	wlr_output_state_finish(&m->pending);
	free(m->pertag);
	free(m);
}

void set_selected_monitor(Monitor *m) { server.selected_monitor = m; }

/* "make|model|serial", or "" without a serial number (virtual and headless
 * outputs, some cheap panels): two such monitors can't be told apart, so those
 * are only matched by connector name. */
void monitor_identity(Monitor *m, char *buf, size_t len) {
	struct wlr_output *o = m->wlr_output;
	if (!o->serial || !o->serial[0]) {
		buf[0] = '\0';
		return;
	}
	snprintf(buf, len, "%s|%s|%s", o->make ? o->make : "",
			 o->model ? o->model : "", o->serial ? o->serial : "");
}

/* Whether c used to live on m (before an unplug or a move away). */
static bool client_home_is(Client *c, Monitor *m) {
	if (c->oldmonid[0]) {
		char id[sizeof(c->oldmonid)];
		monitor_identity(m, id, sizeof(id));
		if (id[0])
			return strcmp(id, c->oldmonid) == 0;
	}
	return c->oldmonname[0] && strcmp(c->oldmonname, m->wlr_output->name) == 0;
}

/* Tags (as single bits) with no window on m. */
static uint32_t monitor_free_tags(Monitor *m, Monitor *ignore) {
	uint32_t used = 0;
	Client *c;
	wl_list_for_each(c, &server.clients, link) {
		if (c->mon == m && c->mon != ignore && !c->iskilling)
			used |= c->tags;
	}
	return TAGMASK & ~used;
}

void monitor_close(Monitor *m) {
	/* update selected_monitor if needed and
	 * move closed monitor's clients to the focused one */
	Client *c = NULL;
	int32_t nmons = wl_list_length(&server.monitors);

	if (server.gesture_drive_mon == m) {
		server.gesture_drive_active = false;
		server.gesture_drive_mon = NULL;
	}

	if (m->isoverview) {
		toggle_overview(&(Arg){0});
	}

	if (!nmons) {
		set_selected_monitor(NULL);
	} else if (m == server.selected_monitor) {
		Monitor *next = NULL;
		Monitor *cand = NULL, *tmp = NULL;
		/* don't switch to disabled monitors */
		wl_list_for_each_safe(cand, tmp, &server.monitors, link) {
			if (cand->wlr_output->enabled) {
				next = cand;
				break;
			}
		}
		set_selected_monitor(next);
	}

	/* The unplugged monitor's tags go to tags that are empty on the monitor
	 * taking its windows, so they don't pile onto what's already there; each
	 * window remembers its tags for when the monitor comes back. Without
	 * enough empty tags they keep their numbers, as before. */
	uint32_t tag_map[33] = {0};
	if (server.selected_monitor) {
		uint32_t free_tags = monitor_free_tags(server.selected_monitor, m);
		uint32_t moving = 0;
		wl_list_for_each(c, &server.clients, link) {
			if (c->mon == m && !c->iskilling)
				moving |= c->tags;
		}
		uint32_t needed = (uint32_t)__builtin_popcount(moving & TAGMASK);
		if (needed && (uint32_t)__builtin_popcount(free_tags) >= needed) {
			for (uint32_t bit = 0; bit < 32; bit++) {
				if (!(moving & (1u << bit)))
					continue;
				uint32_t pick = free_tags & -free_tags; /* lowest free */
				free_tags &= ~pick;
				tag_map[bit] = pick;
			}
		}
	}

	wl_list_for_each(c, &server.clients, link) {
		if (c->mon == m) {
			// record the oldmonname which is used to restore
			if (c->oldmonname[0] == '\0') {
				client_update_oldmonname_record(c, m);
			}
			if (!c->unplug_tags)
				c->unplug_tags = c->tags;
			if (server.selected_monitor && tag_map[__builtin_ctz(c->tags ? c->tags : 1)]) {
				uint32_t mapped = 0;
				for (uint32_t bit = 0; bit < 32; bit++)
					if (c->tags & (1u << bit))
						mapped |= tag_map[bit];
				if (mapped)
					c->tags = mapped;
			}

			if (server.selected_monitor == NULL) {
				if (c->foreign_toplevel) {
					wlr_foreign_toplevel_handle_v1_output_leave(
						c->foreign_toplevel, c->mon->wlr_output);
					wlr_foreign_toplevel_handle_v1_destroy(c->foreign_toplevel);
					c->foreign_toplevel = NULL;
				}

				client_set_group_mon(c, NULL);
			} else {
				client_set_group_mon(c, server.selected_monitor);
			}
		}
	}
	if (server.selected_monitor) {
		client_focus(client_focus_top(server.selected_monitor), 1);
		printstatus(IPC_WATCH_ARRANGGE);
	}
}

void handle_output_request_state(struct wl_listener *listener, void *data) {
	/* This ensures nested backends can be resized */
	Monitor *m = wl_container_of(listener, m, request_state);
	const struct wlr_output_event_request_state *event = data;

	if (event->state->committed == WLR_OUTPUT_STATE_MODE) {

		switch (event->state->mode_type) {
		case WLR_OUTPUT_STATE_MODE_FIXED:
			wlr_output_state_set_mode(&m->pending, event->state->mode);
			break;
		case WLR_OUTPUT_STATE_MODE_CUSTOM:
			wlr_output_state_set_custom_mode(&m->pending,
											 event->state->custom_mode.width,
											 event->state->custom_mode.height,
											 event->state->custom_mode.refresh);
			break;
		}
		handle_output_layout_change(NULL, NULL);
		wlr_output_schedule_frame(m->wlr_output);
		return;
	}

	if (!wlr_output_commit_state(m->wlr_output, event->state)) {
		s9wm_error(false, WLR_ERROR,
					"Backend requested a new state that could not be applied");
	}
}

void create_output(struct wlr_backend *b, void *data) {
	bool *done = data;
	if (*done) {
		return;
	}

	if (wlr_backend_is_wl(b)) {
		wlr_wl_output_create(b);
		*done = true;
	} else if (wlr_backend_is_headless(b)) {
		wlr_headless_add_output(b,
								server.pending_headless_width > 0 ? (uint32_t)server.pending_headless_width : 1920,
								server.pending_headless_height > 0 ? (uint32_t)server.pending_headless_height : 1080);
		*done = true;
	}
#if WLR_HAS_X11_BACKEND
	else if (wlr_backend_is_x11(b)) {
		wlr_x11_output_create(b);
		*done = true;
	}
#endif
}

void handle_output_layout_change(struct wl_listener *listener, void *data) {
	/*
	 * Called whenever the output layout changes: adding or removing a
	 * monitor, changing an output's mode or position, etc. This is where
	 * the change officially happens and we update geometry, window
	 * positions, focus, and the stored configuration in wlroots'
	 * output-manager implementation.
	 */
	struct wlr_output_configuration_v1 *output_config =
		wlr_output_configuration_v1_create();
	Client *c = NULL;
	struct wlr_output_configuration_head_v1 *config_head;
	Monitor *m = NULL;
	int32_t mon_pos_offsetx, mon_pos_offsety, oldx, oldy;

	/* First remove from the layout the disabled monitors */
	wl_list_for_each(m, &server.monitors, link) {
		if (m->wlr_output->enabled)
			continue;
		config_head = wlr_output_configuration_head_v1_create(output_config,
															  m->wlr_output);
		config_head->state.enabled = 0;

		if (m->only_sleep) {
			continue;
		}
		/* Remove this output from the layout to avoid cursor enter inside
		 * it */
		wlr_output_layout_remove(server.output_layout, m->wlr_output);

		monitor_close(m);
		m->m = m->w = (struct wlr_box){0};
	}
	/* Insert outputs that need to */
	wl_list_for_each(m, &server.monitors, link) {
		if (m->wlr_output->enabled &&
			!wlr_output_layout_get(server.output_layout, m->wlr_output))
			wlr_output_layout_add_auto(server.output_layout, m->wlr_output);
	}

	/* Now that we update the output layout we can get its box */
	wlr_output_layout_get_box(server.output_layout, NULL,
							  &server.scene_geometry);

	wlr_scene_node_set_position(&server.root_bg->node, server.scene_geometry.x,
								server.scene_geometry.y);
	wlr_scene_rect_set_size(server.root_bg, server.scene_geometry.width,
							server.scene_geometry.height);

	/* Make sure the clients are hidden when s9wm is locked */
	wlr_scene_node_set_position(&server.locked_bg->node,
								server.scene_geometry.x,
								server.scene_geometry.y);
	wlr_scene_rect_set_size(server.locked_bg, server.scene_geometry.width,
							server.scene_geometry.height);

	wl_list_for_each(m, &server.monitors, link) {
		if (!m->wlr_output->enabled)
			continue;
		config_head = wlr_output_configuration_head_v1_create(output_config,
															  m->wlr_output);

		oldx = m->m.x;
		oldy = m->m.y;
		/* Get the effective monitor geometry to use for surfaces */
		wlr_output_layout_get_box(server.output_layout, m->wlr_output, &m->m);
		m->w = m->m;
		mon_pos_offsetx = m->m.x - oldx;
		mon_pos_offsety = m->m.y - oldy;

		wl_list_for_each(c, &server.clients, link) {
#ifdef XWAYLAND
			// When the monitor scale changes, reapply XWayland scaling and
			// reconfigure windows.
			if (client_is_x11(c) && c->mon == m) {
				xwayland_apply_scale(c);
				if (client_surface(c)->mapped)
					resize(c, c->geom, (ResizeOpts){.interact = 0});
			}
#endif
			// floating window position auto adjust the change of monitor
			// position
			if (c->isfloating && c->mon == m) {
				c->geom.x += mon_pos_offsetx;
				c->geom.y += mon_pos_offsety;
				c->float_geom = c->geom;
				if (VISIBLEON(c, m))
					resize(c, c->geom, (ResizeOpts){.interact = 1});
			}

			// restore window to old monitor
			if (c->mon && c->mon != m && client_surface(c)->mapped &&
				client_home_is(c, m)) {
				if (c->unplug_tags) {
					c->tags = c->unplug_tags & TAGMASK ? c->unplug_tags : c->tags;
					c->unplug_tags = 0;
				}
				client_change_mon(c, m);
			}
		}

		/*
		 must put it under the floating window position adjustment,
		 Otherwise, incorrect floating window calculations will occur here.
		  */
		wlr_scene_output_set_position(m->scene_output, m->m.x, m->m.y);

		if (config.blur && m->blur) {
			wlr_scene_node_set_position(&m->blur->node, m->m.x, m->m.y);
			wlr_scene_optimized_blur_set_size(m->blur, m->m.width, m->m.height);
		}

		special_update_dim(m);

		if (m->lock_surface) {
			struct wlr_scene_tree *scene_tree = m->lock_surface->surface->data;
			wlr_scene_node_set_position(&scene_tree->node, m->m.x, m->m.y);
			wlr_session_lock_surface_v1_configure(m->lock_surface, m->m.width,
												  m->m.height);
		}

		/* Calculate the effective monitor geometry to use for clients */
		arrange_layers(m);
		/* Don't move clients to the left output when plugging monitors */
		arrange(m, false, false);
		/* make sure fullscreen clients have the right size */
		if ((c = client_focus_top(m)) && c->isfullscreen)
			resize(c, m->m, (ResizeOpts){.interact = 0});

		config_head->state.x = m->m.x;
		config_head->state.y = m->m.y;

		if (!server.selected_monitor)
			set_selected_monitor(m);
	}

	if (server.selected_monitor &&
		server.selected_monitor->wlr_output->enabled) {
		wl_list_for_each(c, &server.clients, link) {
			if (!c->mon && client_surface(c)->mapped) {
				c->mon = server.selected_monitor;
				reset_foreign_tolevel(c, NULL, c->mon);
			}
			if (c->tags == 0 && !c->is_in_scratchpad) {
				c->tags = server.selected_monitor
							  ->tagset[server.selected_monitor->seltags];
				set_size_per(server.selected_monitor, c, false);
			}
		}
		client_focus(client_focus_top(server.selected_monitor), 1);
		if (server.selected_monitor->lock_surface) {
			client_notify_enter(server.selected_monitor->lock_surface->surface,
								wlr_seat_get_keyboard(server.seat));
			client_activate_surface(
				server.selected_monitor->lock_surface->surface, 1);
		}
	}

	/* FIXME: figure out why the cursor image is at 0,0 after turning all
	 * the monitors on.
	 * Move the cursor image where it used to be. It does not generate a
	 * wl_pointer.motion event for the clients, it's only the image what
	 * it's at the wrong position after all. */
	wlr_cursor_move(server.cursor, NULL, 0, 0);

	wlr_output_manager_v1_set_configuration(server.output_manager,
											output_config);

	/* Updates xdg-output details after layout changes. */
	xdg_output_update_all();

#ifdef XWAYLAND
	/* XWayland's output list may have changed (hotplug, DPMS or a config
	 * reload). Reapply the primary output selected by the monitor rules. */
	xwayland_primary_update();
#endif
}

void handle_output_manager_apply(struct wl_listener *listener, void *data) {
	struct wlr_output_configuration_v1 *config = data;
	output_manager_apply_or_test(config, 0);
}

void output_manager_apply_or_test(struct wlr_output_configuration_v1 *config,
								  int32_t test) {
	/*
	 * Called when a client such as wlr-randr requests a change in output
	 * configuration. This is only one way that the layout can be changed,
	 * so any Monitor information should be updated by updatemons() after an
	 * output_layout.change event, not here.
	 */
	struct wlr_output_configuration_head_v1 *config_head;
	int32_t ok = 1;

	wl_list_for_each(config_head, &config->heads, link) {
		struct wlr_output *wlr_output = config_head->state.output;
		Monitor *m = wlr_output->data;
		struct wlr_output_state state;

		/* Ensure displays previously disabled by
		 * wlr-output-power-management-v1 are properly handled*/
		m->only_sleep = 0;

		wlr_output_state_init(&state);
		wlr_output_state_set_enabled(&state, config_head->state.enabled);
		if (!config_head->state.enabled)
			goto apply_or_test;

		if (config_head->state.mode)
			wlr_output_state_set_mode(&state, config_head->state.mode);
		else
			wlr_output_state_set_custom_mode(
				&state, config_head->state.custom_mode.width,
				config_head->state.custom_mode.height,
				config_head->state.custom_mode.refresh);

		wlr_output_state_set_transform(&state, config_head->state.transform);
		wlr_output_state_set_scale(&state, config_head->state.scale);

		if (config_head->state.adaptive_sync_enabled) {
			enable_adaptive_sync(m, &state);
		} else {
			disable_adaptive_sync(m, &state);
		}

	apply_or_test:
		ok &= test ? wlr_output_test_state(wlr_output, &state)
				   : wlr_output_commit_state(wlr_output, &state);

		/* Don't move monitors if position wouldn't change, this to avoid
		 * wlroots marking the output as manually configured.
		 * wlr_output_layout_add does not like disabled outputs */
		if (!test && wlr_output->enabled &&
			(m->m.x != config_head->state.x || m->m.y != config_head->state.y))
			wlr_output_layout_add(server.output_layout, wlr_output,
								  config_head->state.x, config_head->state.y);

		wlr_output_state_finish(&state);
	}

	if (ok)
		wlr_output_configuration_v1_send_succeeded(config);
	else
		wlr_output_configuration_v1_send_failed(config);
	wlr_output_configuration_v1_destroy(config);

	handle_output_layout_change(NULL, NULL);
}

void handle_output_manager_test(struct wl_listener *listener, void *data) {
	struct wlr_output_configuration_v1 *config = data;
	output_manager_apply_or_test(config, 1);
}

void handle_output_power_manager_set_mode(struct wl_listener *listener,
										  void *data) {
	struct wlr_output_power_v1_set_mode_event *event = data;
	Monitor *m = event->output->data;

	if (!m)
		return;

	wlr_output_state_set_enabled(&m->pending, event->mode);
	s9wm_output_commit(m);
	m->only_sleep = !event->mode;
	handle_output_layout_change(NULL, NULL);
}

void monitor_stop_skip_frame_timer(Monitor *m) {
	if (m->skip_frame_timeout)
		wl_event_source_timer_update(m->skip_frame_timeout, 0);
	m->skiping_frame = false;
	m->resizing_count_pending = 0;
	m->resizing_count_current = 0;
}

int monitor_skip_frame_timeout_callback(void *data) {
	Monitor *m = data;
	Client *c, *tmp;

	wl_list_for_each_safe(c, tmp, &server.clients, link) {
		c->configure_serial = 0;
	}

	monitor_stop_skip_frame_timer(m);
	wlr_output_schedule_frame(m->wlr_output);

	return 1;
}

void monitor_check_skip_frame_timeout(Monitor *m) {
	if (m->skiping_frame &&
		m->resizing_count_pending == m->resizing_count_current) {
		return;
	}

	if (m->skip_frame_timeout) {
		m->resizing_count_current = m->resizing_count_pending;
		m->skiping_frame = true;
		wl_event_source_timer_update(m->skip_frame_timeout, 100); // 100ms
	}
}


static int client_frame_delay_fire(void *data) {
	Client *c = data;
	if (!c->iskilling && c->mon && client_surface(c)->mapped &&
		c->scene->node.enabled) {
		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		client_send_frame_done(c, &now);
	}
	return 0;
}

struct frame_done_ctx {
	struct wlr_scene_output *scene_output;
	struct wlr_scene_frame_done_event event;
	int64_t next_render_ns, now_ns;
};

static void frame_done_iter(struct wlr_scene_buffer *buffer, int sx, int sy,
							void *data) {
	(void)sx;
	(void)sy;
	struct frame_done_ctx *ctx = data;
	if (buffer->primary_output != ctx->scene_output)
		return;
	struct wlr_scene_surface *ss = wlr_scene_surface_try_from_buffer(buffer);
	Client *c = NULL;
	if (ss)
		toplevel_from_wlr_surface(ss->surface, &c, NULL);
	if (c && c->max_render_time > 0) {
		int64_t wait = ctx->next_render_ns -
					   (int64_t)c->max_render_time * 1000000LL - ctx->now_ns;
		if (wait >= 1000000LL) {
			if (!c->frame_delay_timer)
				c->frame_delay_timer = wl_event_loop_add_timer(
					server.event_loop, client_frame_delay_fire, c);
			if (c->frame_delay_timer) {
				wl_event_source_timer_update(c->frame_delay_timer,
											 (int)(wait / 1000000LL));
				return;
			}
		}
	}
	wlr_scene_buffer_send_frame_done(buffer, &ctx->event);
}

/* Frame callbacks: right away, except for windows with max_render_time,
 * which get theirs just early enough to draw before s9wm's next frame, so
 * what they show is as fresh as possible. */
static void monitor_send_frame_done(Monitor *m, struct timespec *now) {
	bool any = false;
	Client *c;
	wl_list_for_each(c, &server.clients, link) {
		if (c->max_render_time > 0 && c->mon == m) {
			any = true;
			break;
		}
	}
	int64_t next = any ? frame_pacing_next_render_ns(m) : 0;
	if (next <= 0) {
		wlr_scene_output_send_frame_done(m->scene_output, now);
		return;
	}
	struct frame_done_ctx ctx = {
		.scene_output = m->scene_output,
		.event = {.output = m->scene_output, .when = *now},
		.next_render_ns = next,
		.now_ns = (int64_t)now->tv_sec * 1000000000LL + now->tv_nsec,
	};
	wlr_scene_node_for_each_buffer(&server.scene->tree.node, frame_done_iter,
								   &ctx);
}

/* Each monitor steps only the animations it shows, on its own refresh: with a
 * 310 Hz and a 165 Hz screen neither drives the other's windows, and an
 * animation on one never wakes the other. Windows without a monitor, or on
 * one that is off, are stepped by whichever monitor draws; so are the few
 * fade-outs of closed windows, whose monitor may already be gone. */
static bool frame_owns(Monitor *m, Monitor *owner) {
	return !owner || owner == m || !owner->wlr_output->enabled;
}

void handle_output_frame(struct wl_listener *listener, void *data) {
	Monitor *m = wl_container_of(listener, m, frame);
	Client *c = NULL, *tmp = NULL;
	LayerSurface *l = NULL, *tmpl = NULL;
	int32_t i;
	struct wl_list *layer_list;
	struct timespec now;
	bool need_more_frames = false;
	bool resizing_on_this_mon = false;

	if (server.session && !server.session->active) {
		return;
	}

	if (!m->wlr_output->enabled || !server.allow_frame_scheduling)
		return;

	/* Game mode caps the monitors the game isn't on. */
	if (!gamemode_frame_allowed(m))
		return;

	/* Draw as close to vblank as the measured frame cost allows. */
	if (frame_pacing_defer(m))
		return;

	// Draws layers and fade-out effects.
	for (i = 0; i < LENGTH(m->layers); i++) {
		layer_list = &m->layers[i];
		wl_list_for_each_safe(l, tmpl, layer_list, link) {
			need_more_frames = layer_draw_frame(l) || need_more_frames;
		}
	}

	wl_list_for_each_safe(c, tmp, &server.fadeout_clients, fadeout_link) {
		need_more_frames = client_draw_fadeout_frame(c) || need_more_frames;
	}

	wl_list_for_each_safe(l, tmpl, &server.fadeout_layers, fadeout_link) {
		need_more_frames = layer_draw_fadeout_frame(l) || need_more_frames;
	}

	wl_list_for_each(c, &server.clients, link) {
		if (frame_owns(m, c->mon))
			need_more_frames = client_draw_frame(c) || need_more_frames;
		if (c->game_res_w > 0 && c->mon == m)
			client_game_scale_apply(c);

		if (!c->force_render && c->configure_serial &&
			client_is_rendered_on_mon(c, m))
			resizing_on_this_mon = true;
	}

	if (!config.animations && !server.grab_client && !need_more_frames &&
		resizing_on_this_mon) {
		monitor_check_skip_frame_timeout(m);
		frame_pacing_skipped(m);
		goto skip;
	}

	if (m->skiping_frame) {
		monitor_stop_skip_frame_timer(m);
	}

	s9wm_scene_output_commit(m->scene_output, &m->pending);

skip:
	// Sends frame-done notifications.
	clock_gettime(CLOCK_MONOTONIC, &now);
	monitor_send_frame_done(m, &now);

	// If more frames are needed, ensure this monitor's next frame is scheduled.
	if (need_more_frames && server.allow_frame_scheduling) {
		wlr_output_schedule_frame(m->wlr_output);
	}
}

/* VRR for this fullscreen client: its own window rule, or game mode with
 * gamemode_vrr on. */
static bool wants_fullscreen_vrr(Client *c) {
	return c->vrr_only_fullscreen > 0 ||
		   (config.gamemode_vrr && gamemode_active());
}

void check_vrr_enable(Client *c) {
	Monitor *m = c && c->mon ? c->mon : server.selected_monitor;

	if (!m)
		return;

	if (!c && m && !m->iscleanuping && m->is_vrr_enabling &&
		!m->vrr_global_enable) {
		disable_adaptive_sync(m, &m->pending);
		s9wm_output_commit(m);
		return;
	}

	if (!c)
		return;

	if (VISIBLEON(c, c->mon) && wants_fullscreen_vrr(c) && c->isfullscreen &&
		!c->mon->is_vrr_enabling) {
		enable_adaptive_sync(c->mon, &m->pending);
		s9wm_output_commit(m);
		return;
	}

	if (!c->mon->is_vrr_enabling && c->mon->vrr_global_enable) {
		enable_adaptive_sync(c->mon, &m->pending);
		s9wm_output_commit(m);
	} else if (c->mon->is_vrr_enabling && !c->mon->vrr_global_enable &&
			   (!wants_fullscreen_vrr(c) || !c->isfullscreen)) {
		disable_adaptive_sync(c->mon, &m->pending);
		s9wm_output_commit(m);
	}
}

/*
 * Output / Monitor: output creation/destruction, mode/adaptive sync/ICC,
 * output manager protocol, rendering, and frame-skip control.
 */
static void do_renderer_recreate(void *data) {
	struct wlr_renderer *old_drw = server.renderer;
	struct wlr_allocator *old_alloc = server.allocator;
	struct Monitor *m = NULL;

	server.recreate_renderer_source = NULL;

	if (!(server.renderer = fx_renderer_create(server.backend)))
		die("couldn't recreate renderer");

	if (!(server.allocator =
			  wlr_allocator_autocreate(server.backend, server.renderer)))
		die("couldn't recreate allocator");

	wl_list_remove(&server.gpu_reset_listener.link);
	wl_signal_add(&server.renderer->events.lost, &server.gpu_reset_listener);

	wlr_compositor_set_renderer(server.compositor, server.renderer);

	wl_list_for_each(m, &server.monitors, link) {
		wlr_output_init_render(m->wlr_output, server.allocator,
							   server.renderer);
		cursor_plane_setup(m->wlr_output);
	}

	wlr_allocator_destroy(old_alloc);
	wlr_renderer_destroy(old_drw);
}

void handle_renderer_lost(struct wl_listener *listener, void *data) {
	if (server.recreate_renderer_source)
		return;

	s9wm_error(true, WLR_DEBUG, "gpu reset");

	server.recreate_renderer_source =
		wl_event_loop_add_idle(server.event_loop, do_renderer_recreate, NULL);
}

void setgaps(int32_t oh, int32_t ov, int32_t ih, int32_t iv) {
	if (!server.selected_monitor)
		return;
	if (server.selected_monitor->pertag &&
		is_special_active(server.selected_monitor)) {
		server.selected_monitor->special_gappoh = S9WM_MAX(oh, 0);
		server.selected_monitor->special_gappov = S9WM_MAX(ov, 0);
		server.selected_monitor->special_gappih = S9WM_MAX(ih, 0);
		server.selected_monitor->special_gappiv = S9WM_MAX(iv, 0);
	} else {
		server.selected_monitor->gappoh = S9WM_MAX(oh, 0);
		server.selected_monitor->gappov = S9WM_MAX(ov, 0);
		server.selected_monitor->gappih = S9WM_MAX(ih, 0);
		server.selected_monitor->gappiv = S9WM_MAX(iv, 0);
	}
	arrange(server.selected_monitor, false, false);
}
