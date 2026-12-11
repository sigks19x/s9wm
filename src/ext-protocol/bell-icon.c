#include "s9wm/ext-protocol/bell-icon.h"
#include "s9wm/common/server.h"
#include "s9wm/ipc/ipc.h"
#include "s9wm/manage/client.h"
#include "s9wm/manage/monitor.h"
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_xdg_system_bell_v1.h>
#include <wlr/types/wlr_xdg_toplevel_icon_v1.h>

static struct wl_listener bell_ring;
static struct wl_listener bell_destroy;

static void handle_bell_ring(struct wl_listener *listener, void *data) {
	struct wlr_xdg_system_bell_v1_ring_event *event = data;
	Client *c = NULL;

	if (!event->surface)
		return;
	toplevel_from_wlr_surface(event->surface, &c, NULL);
	if (!c || c->isurgent || c == client_focus_top(server.selected_monitor))
		return;

	c->isurgent = 1;
	if (client_surface(c)->mapped)
		client_update_border_color(c);
	printstatus(IPC_WATCH_ARRANGGE);
}

static void handle_bell_destroy(struct wl_listener *listener, void *data) {
	wl_list_remove(&bell_ring.link);
	wl_list_remove(&bell_destroy.link);
}

void bell_icon_init(void) {
	struct wlr_xdg_system_bell_v1 *bell =
		wlr_xdg_system_bell_v1_create(server.display, 1);
	if (bell) {
		bell_ring.notify = handle_bell_ring;
		wl_signal_add(&bell->events.ring, &bell_ring);
		bell_destroy.notify = handle_bell_destroy;
		wl_signal_add(&bell->events.destroy, &bell_destroy);
	}

	struct wlr_xdg_toplevel_icon_manager_v1 *icons =
		wlr_xdg_toplevel_icon_manager_v1_create(server.display, 1);
	if (icons) {
		static int sizes[] = {16, 24, 32, 48, 64};
		wlr_xdg_toplevel_icon_manager_v1_set_sizes(
			icons, sizes, sizeof(sizes) / sizeof(sizes[0]));
	}
}
