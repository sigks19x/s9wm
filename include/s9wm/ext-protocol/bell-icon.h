#ifndef __EXT_PROTOCOL_BELL_ICON_H__
#define __EXT_PROTOCOL_BELL_ICON_H__ 1

/*
 * xdg-system-bell-v1: a ring marks the window urgent (border + IPC + workspace
 * urgency), unless it's the focused one.
 * xdg-toplevel-icon-v1: clients may hand us their icon instead of guessing it
 * from the app id. Advertised so toolkits stop warning; s9wm draws no icons yet.
 */
void bell_icon_init(void);

#endif
