/*
 * Tell logind (systemd-logind or elogind) whether the session is locked, so
 * `loginctl show-session -p LockedHint`, power managers and remote-desktop
 * tools see the same state the screen shows (see THIRD_PARTY_LICENSES).
 *
 * The call is sent without waiting for a reply: a slow or missing system bus
 * must never hold up the compositor.
 */
#include "s9wm/manage/lockhint.h"

#include <stdbool.h>
#include <wlr/util/log.h>

#ifdef HAVE_SDBUS
#include <systemd/sd-bus.h>

void lockhint_set(bool locked) {
	static int last = -1;
	if (last == (int)locked)
		return;
	sd_bus *bus = NULL;
	sd_bus_message *m = NULL;
	int r = sd_bus_open_system(&bus);
	if (r < 0)
		goto out;
	r = sd_bus_message_new_method_call(
		bus, &m, "org.freedesktop.login1", "/org/freedesktop/login1/session/auto",
		"org.freedesktop.login1.Session", "SetLockedHint");
	if (r >= 0)
		r = sd_bus_message_append(m, "b", (int)locked);
	if (r >= 0)
		r = sd_bus_message_set_expect_reply(m, 0);
	if (r >= 0)
		r = sd_bus_send(bus, m, NULL);
out:
	if (r < 0) {
		wlr_log(WLR_DEBUG, "logind LockedHint=%d not sent (%d)", locked, r);
	} else {
		last = locked;
	}
	sd_bus_message_unref(m);
	if (bus)
		sd_bus_flush_close_unref(bus);
}
#else
void lockhint_set(bool locked) { (void)locked; }
#endif
