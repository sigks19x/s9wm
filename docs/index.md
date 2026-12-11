---
title: Introduction
description: A lightweight and feature-rich Wayland compositor based on dwl.
---


**s9wm** is a Wayland compositor based on [dwl](https://codeberg.org/dwl/dwl/). It aims to be as lightweight as `dwl` and can be built completely within a few seconds, without compromising on functionality.

> **Philosophy:** **Lightweight & Fast**: s9wm is designed to be minimal yet functional. It compiles in seconds and offers a robust set of features out of the box.

## Made for Kusanagi

s9wm is the window manager half of a desktop; the other half is [Kusanagi](https://github.com/sigks19x/Kusanagi-Shell), a shell with a bar, launcher, control center, wallpapers, lock and login screens. See [Using s9wm with Kusanagi](/docs/kusanagi).

## Feature Highlights

Beyond basic window management, s9wm provides a rich set of features designed for a modern Wayland experience.

- **[Animations](/docs/visuals/animations)** — Smooth, customizable animations for opening, moving, closing windows and tag switching.
- **[Layouts](/docs/window-management/layouts)** — Supports Scroller, Master-Stack, Monocle, Grid, Deck, and more, with per-tag layouts.
- **[Visual Effects](/docs/visuals/effects)** — Built-in blur, shadows, corner radius, and opacity effects powered by scenefx.
- **[Performance & gaming](/docs/performance)** — NVIDIA hardware cursor, 8 kHz mouse coalescing, frame pacing, real-time priority, built-in game mode with VRR, per-game render resolution.
- **[IPC & Scripting](/docs/ipc)** — Control the compositor externally with robust IPC support for custom scripts and widgets.

## Additional Features

- **XWayland Support** — Excellent compatibility for legacy X11 applications.
- **Tag System** — Uses tags instead of workspaces, allowing separate window layouts for each tag.
- **Input Methods** — Great support for text input v2/v3 (Fcitx5, IBus).
- **Window States** — Rich states including swallow, minimize, maximize, fullscreen, and overlay.
- **Hot-Reload Config** — Simple external configuration that supports hot-reloading without restarting.
- **Scratchpads** — Support for both Sway-like and named scratchpads.

## Community

- **[GitHub Issues](https://github.com/sigks19x/s9wm/issues)** — Report bugs and request features.

## Acknowledgements

This project is built upon the hard work of several open-source projects:

- **[wlroots](https://gitlab.freedesktop.org/wlroots/wlroots)** — Implementation of the Wayland protocol.
- **[mwc](https://github.com/nikoloc/mwc)** — Basal window animation reference.
- **[dwl](https://codeberg.org/dwl/dwl)** — Basal dwl features.
- **[sway](https://github.com/swaywm/sway)** — Sample implementation of the Wayland protocol.
- **[scenefx](https://github.com/wlrfx/scenefx)** — Library to simplify adding window effects.
