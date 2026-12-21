# Changelog

## 0.2.0

- `meson test` runs a headless smoke test: two outputs, every shipped config, windows on tags,
  the session lock (including a locker that crashes) and a clean exit.
- If the screen locker crashes, the session stays locked and a new locker can take over.
  `s9msg get lock` reports the state, and logind's LockedHint follows it.
- Pointer locks work with absolute devices (tablets in mouse mode, VM and remote-desktop
  pointers): their motion goes to the game as relative motion and the cursor stays put.
- Each monitor steps only its own animations and schedules only its own frames.
- Tearing hints are read live, so a hint sent before the window was mapped still counts.
- Repeated identical window titles no longer cause redraws or IPC events.
- Monitor rules: the last matching rule wins at startup too, as it does on reload.
- `source=` loops in the config are caught.
- `examples/kusanagi.conf` matches the current Kusanagi: it pulls in the keys, window settings,
  screens and rules set in Kusanagi's settings.

## 0.1.0

First release.
