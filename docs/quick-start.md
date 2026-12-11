---
title: Quick Start
description: Basic configuration and first steps with s9wm.
---

Now that you have s9wm installed, let's get your environment set up.

## Initial Setup

1. **Create Configuration Directory**

   s9wm looks for configuration files in `~/.config/s9wm/`.

   ```bash
   mkdir -p ~/.config/s9wm
   ```

2. **Copy Default Config**

   A default configuration file is provided at `/etc/s9wm/config.conf`. Copy it to your local directory to start customizing.

   ```bash
   cp /etc/s9wm/config.conf ~/.config/s9wm/config.conf
   ```

3. **Launch s9wm**

   You can now start the compositor from your TTY.

   ```bash
   s9wm
   ```

   Optional: To specify a custom config file path:

   ```bash
   s9wm -c /path/to/your/config.conf
   ```

## Essential Keybindings

s9wm uses the following keybinds by default:

| Key Combination | Action |
| :--- | :--- |
| `Alt` + `Return` | Open Terminal (defaults to `foot`) |
| `Alt` + `Space` | Open Launcher (defaults to `rofi`) |
| `Alt` + `Q` | Close (Kill) the active window |
| `Super` + `M` | Quit s9wm |
| `Super` + `F` | Toggle Fullscreen |
| `Alt` + `Arrow Keys` | Move focus (Left, Right, Up, Down) |
| `Ctrl` + `1-9` | Switch to Tag 1-9 |
| `Alt` + `1-9` | Move window to Tag 1-9 |

> **Warning:** Some default bindings rely on specific tools like `foot` (terminal) and `rofi` (launcher). Ensure you have them installed or update your `config.conf` to use your preferred alternatives.

## Recommended Tools

To get a fully functional desktop experience, we recommend installing the following components:

| Category | Recommended Tools |
| :--- | :--- |
| Application Launcher | rofi, bemenu, wmenu, fuzzel |
| Terminal Emulator | foot, wezterm, alacritty, kitty, ghostty |
| Status Bar | waybar, eww, quickshell, ags |
| Desktop Shell | [Kusanagi](kusanagi.md) (made for s9wm) |
| Wallpaper Setup | awww(swww), swaybg |
| Notification Daemon | swaync, dunst, mako |
| Desktop Portal | xdg-desktop-portal, xdg-desktop-portal-wlr, xdg-desktop-portal-gtk |
| Clipboard | wl-clipboard, wl-clip-persist, cliphist |
| Gamma Control / Night Light | wlsunset, gammastep |
| Miscellaneous | xfce-polkit, wlogout |

## Example Configuration


```bash
```

## Next Steps

Now that you are up and running, dive deeper into customizing s9wm:

- [Configure Monitors](/docs/configuration/monitors) — Set up resolution, scaling, and multi-monitor layouts.
- [Window Rules](/docs/window-management/rules#window-rules) — Define how specific applications should behave.
- [Appearance](/docs/visuals/theming) — Customize colors, borders, gaps, and effects.
