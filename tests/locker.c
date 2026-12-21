// A minimal ext-session-lock client for the smoke test.
//   s9-test-locker unlock   lock, then unlock cleanly and exit 0
//   s9-test-locker crash    lock, then die without unlocking (as a crashed locker would)
//   s9-test-locker hold     lock and wait until killed
// Prints "locked" once the compositor confirms the lock, "finished" if it refuses it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wayland-client.h>

#include "ext-session-lock-v1-client-protocol.h"

static struct ext_session_lock_manager_v1 *manager;
static int locked, finished;

static void reg_global(void *data, struct wl_registry *reg, uint32_t name,
					   const char *iface, uint32_t version) {
	if (strcmp(iface, ext_session_lock_manager_v1_interface.name) == 0)
		manager = wl_registry_bind(reg, name,
								   &ext_session_lock_manager_v1_interface, 1);
}

static void reg_remove(void *data, struct wl_registry *reg, uint32_t name) {}

static const struct wl_registry_listener reg_listener = {
	.global = reg_global,
	.global_remove = reg_remove,
};

static void lock_locked(void *data, struct ext_session_lock_v1 *lock) {
	locked = 1;
}

static void lock_finished(void *data, struct ext_session_lock_v1 *lock) {
	finished = 1;
}

static const struct ext_session_lock_v1_listener lock_listener = {
	.locked = lock_locked,
	.finished = lock_finished,
};

int main(int argc, char **argv) {
	const char *mode = argc > 1 ? argv[1] : "unlock";
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) {
		fprintf(stderr, "locker: no wayland display\n");
		return 2;
	}
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_listener, NULL);
	wl_display_roundtrip(dpy);
	if (!manager) {
		fprintf(stderr, "locker: no ext_session_lock_manager_v1\n");
		return 2;
	}
	struct ext_session_lock_v1 *lock = ext_session_lock_manager_v1_lock(manager);
	ext_session_lock_v1_add_listener(lock, &lock_listener, NULL);
	while (!locked && !finished && wl_display_dispatch(dpy) != -1)
		;
	if (finished) {
		puts("finished");
		return 1;
	}
	puts("locked");
	fflush(stdout);
	if (strcmp(mode, "crash") == 0) {
		_exit(0); // no unlock, no destroy: the compositor just sees the client vanish
	}
	if (strcmp(mode, "hold") == 0) {
		while (wl_display_dispatch(dpy) != -1)
			;
		return 0;
	}
	ext_session_lock_v1_unlock_and_destroy(lock);
	wl_display_roundtrip(dpy);
	wl_display_disconnect(dpy);
	return 0;
}
