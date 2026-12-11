#include "s9wm/manage/gamemode.h"
#include "s9wm/animation/client.h"
#include "s9wm/animation/common.h"
#include "s9wm/common/server.h"
#include "s9wm/common/util.h"
#include "s9wm/config/parse.h"
#include "s9wm/manage/client.h"
#include "s9wm/manage/misc.h"
#include "s9wm/manage/monitor.h"

#include <time.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/util/box.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_content_type_v1.h>
#include <wlr/util/log.h>

void reset_blur_params(void);

#define GM_MAX_MONITORS 16

static struct {
	bool active, effects_off;
	int32_t override; /* -1 auto, 0 off, 1 on */
	const char *reason;
	char app_id[128];
	Monitor *game_mon;

	/* the user's values, restored on exit */
	int32_t blur, shadows, layer_shadows, animations, layer_animations;
	uint32_t pointer_coalesce_ms;
} gm = {.override = -1, .reason = "off"};

static struct wlr_content_type_manager_v1 *content_type;
static struct wl_listener status_listener;

static struct {
	Monitor *m;
	struct wl_event_source *timer;
	uint64_t last_ms;
} throttle[GM_MAX_MONITORS];

static uint64_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

static Client *focused_client(void) {
	if (!server.selected_monitor)
		return NULL;
	Client *c = client_focus_top(server.selected_monitor);
	return c && !c->iskilling ? c : NULL;
}

/* Why c should run in game mode, or NULL. */
static const char *game_reason(Client *c) {
	if (!c)
		return NULL;
	struct wlr_surface *surface = client_surface(c);
	if (content_type && surface &&
		wlr_surface_get_content_type_v1(content_type, surface) ==
			WP_CONTENT_TYPE_V1_TYPE_GAME)
		return "content-type";
	const char *appid = client_get_appid(c);
	if (config.gamemode_apps && config.gamemode_apps[0] && appid &&
		regex_match(config.gamemode_apps, appid))
		return "app";
	if (config.gamemode_auto && c->isfullscreen)
		return "fullscreen";
	return NULL;
}

static void effects_apply(bool off) {
	if (off == gm.effects_off)
		return;
	gm.effects_off = off;
	if (off) {
		gm.blur = config.blur;
		gm.shadows = config.shadows;
		gm.layer_shadows = config.layer_shadows;
		gm.animations = config.animations;
		gm.layer_animations = config.layer_animations;
		gm.pointer_coalesce_ms = config.pointer_coalesce_ms;
		config.blur = config.shadows = config.layer_shadows = 0;
		config.animations = config.layer_animations = 0;
		config.pointer_coalesce_ms = 0;
	} else {
		config.blur = gm.blur;
		config.shadows = gm.shadows;
		config.layer_shadows = gm.layer_shadows;
		config.animations = gm.animations;
		config.layer_animations = gm.layer_animations;
		config.pointer_coalesce_ms = gm.pointer_coalesce_ms;
	}
	reset_blur_params();

	Client *c;
	wl_list_for_each(c, &server.clients, link) {
		if (!c->iskilling && c->mon)
			client_apply_focus_opacity(c);
	}
	request_fresh_all_monitors();
}

static void set_active(bool on, const char *reason, Client *c) {
	Monitor *mon = on && c ? c->mon : NULL;
	const char *appid = c ? client_get_appid(c) : NULL;

	if (on == gm.active && gm.game_mon == mon &&
		(!on || strcmp(gm.app_id, appid ? appid : "") == 0)) {
		gm.reason = on ? reason : "off";
		return;
	}

	bool was = gm.active;
	gm.active = on;
	gm.reason = on ? reason : "off";
	gm.game_mon = mon;
	snprintf(gm.app_id, sizeof(gm.app_id), "%s", on && appid ? appid : "");

	effects_apply(on);
	check_idle_inhibitor(NULL);
	if (config.gamemode_vrr)
		check_vrr_enable(on ? c : focused_client());
	if (!on) {
		/* release throttled monitors right away */
		for (int i = 0; i < GM_MAX_MONITORS; i++)
			if (throttle[i].m)
				wlr_output_schedule_frame(throttle[i].m->wlr_output);
	}
	if (was != on)
		wlr_log(WLR_INFO, "game mode %s (%s%s%s)", on ? "on" : "off",
				gm.reason, gm.app_id[0] ? ", " : "", gm.app_id);
}

void gamemode_update(void) {
	Client *c = focused_client();
	if (gm.override == 1) {
		set_active(true, "manual", c);
		return;
	}
	if (gm.override == 0) {
		set_active(false, NULL, NULL);
		return;
	}
	const char *why = game_reason(c);
	set_active(why != NULL, why, c);
}

static void handle_status(struct wl_listener *listener, void *data) {
	gamemode_update();
}

void gamemode_init(void) {
	content_type = wlr_content_type_manager_v1_create(server.display, 1);
	status_listener.notify = handle_status;
	wl_signal_add(&server.print_status_signal, &status_listener);
}

/* While effects are suspended the config was re-read (full_reload: every
 * value is the user's again) or one option was set (only a value that is now
 * non-zero was changed by the user). Remember those values for the restore
 * and keep the effects off. */
void gamemode_config_changed(bool full_reload) {
	if (!gm.effects_off)
		return;
#define KEEP(field)                                                            \
	do {                                                                       \
		if (full_reload || config.field)                                       \
			gm.field = config.field;                                           \
		config.field = 0;                                                      \
	} while (0)
	KEEP(blur);
	KEEP(shadows);
	KEEP(layer_shadows);
	KEEP(animations);
	KEEP(layer_animations);
	KEEP(pointer_coalesce_ms);
#undef KEEP
}

bool gamemode_active(void) { return gm.active; }
bool gamemode_effects_off(void) { return gm.effects_off; }
const char *gamemode_reason(void) { return gm.reason; }
const char *gamemode_app_id(void) { return gm.app_id; }
int32_t gamemode_override(void) { return gm.override; }

static int32_t throttle_timer(void *data) {
	Monitor *m = data;
	Monitor *it;
	wl_list_for_each(it, &server.monitors, link) {
		if (it == m && m->wlr_output && m->wlr_output->enabled)
			wlr_output_schedule_frame(m->wlr_output);
	}
	return 0;
}

bool gamemode_frame_allowed(Monitor *m) {
	if (!gm.active || config.gamemode_bg_fps <= 0 || m == gm.game_mon ||
		m == server.selected_monitor || !gm.game_mon)
		return true;
	/* the cursor stays smooth wherever it is */
	if (wlr_box_contains_point(&m->m, server.cursor->x, server.cursor->y))
		return true;

	int slot = -1, free_slot = -1;
	for (int i = 0; i < GM_MAX_MONITORS; i++) {
		if (throttle[i].m == m) {
			slot = i;
			break;
		}
		if (!throttle[i].m && free_slot < 0)
			free_slot = i;
	}
	if (slot < 0) {
		if (free_slot < 0)
			return true;
		slot = free_slot;
		throttle[slot].m = m;
		throttle[slot].timer = wl_event_loop_add_timer(server.event_loop,
													   throttle_timer, m);
		throttle[slot].last_ms = 0;
	}

	uint64_t interval = 1000 / (uint64_t)config.gamemode_bg_fps;
	uint64_t now = now_ms();
	uint64_t since = now - throttle[slot].last_ms;
	if (since >= interval) {
		throttle[slot].last_ms = now;
		return true;
	}
	if (throttle[slot].timer)
		wl_event_source_timer_update(throttle[slot].timer,
									 (int32_t)(interval - since));
	return false;
}

void gamemode_monitor_destroyed(Monitor *m) {
	for (int i = 0; i < GM_MAX_MONITORS; i++) {
		if (throttle[i].m == m) {
			if (throttle[i].timer)
				wl_event_source_remove(throttle[i].timer);
			throttle[i].m = NULL;
			throttle[i].timer = NULL;
		}
	}
	if (gm.game_mon == m)
		gm.game_mon = NULL;
}

int32_t gamemode_dispatch(int32_t mode) {
	if (mode == -1)
		gm.override = gm.active ? 0 : 1;
	else if (mode == 2)
		gm.override = -1;
	else
		gm.override = mode ? 1 : 0;
	gamemode_update();
	return 0;
}
