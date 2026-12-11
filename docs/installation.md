---
title: Installation
description: Build and install s9wm from source, or use the Nix flake.
---

s9wm needs wlroots 0.20 and scenefx 0.5. Below: the source build, how to start a session, and the Nix flake.

## Building from Source

s9wm isn't in distribution repositories yet, so it's built from source. It takes a few seconds.

> **Info:** Ensure the following dependencies are installed before proceeding:
>
> - `wayland`
> - `wayland-protocols`
> - `libinput`
> - `libdrm`
> - `libxkbcommon`
> - `pixman`
> - `libdisplay-info`
> - `libliftoff`
> - `hwdata`
> - `seatd`
> - `pcre2`
> - `pango`
> - `cjson`
> - `pixman`
> - `xorg-xwayland`
> - `libxcb`

You will need to build `wlroots` and `scenefx` manually as well.

1. **Build wlroots**
   Clone and install the specific version required (check README for latest version).

   ```bash
   git clone -b 0.20.2 https://gitlab.freedesktop.org/wlroots/wlroots.git
   cd wlroots
   meson build -Dprefix=/usr
   sudo ninja -C build install
   ```

2. **Build scenefx**
   This library handles the visual effects.

   ```bash
   git clone -b 0.5 https://github.com/wlrfx/scenefx.git
   cd scenefx
   meson build -Dprefix=/usr
   sudo ninja -C build install
   ```

3. **Build s9wm**
   Finally, compile the compositor itself.
   ```bash
   git clone https://github.com/sigks19x/s9wm
   cd s9wm
   meson build -Dprefix=/usr
   sudo ninja -C build install
   ```

## Starting a session

`sudo ninja -C build install` installs:

- `s9wm`, `s9msg` and `s9nag` binaries,
- the `s9wm-session` launcher and a `s9wm.desktop` session file for display managers,
- default configs in `/etc/s9wm/` and the portal config `s9wm-portals.conf`.

Pick **s9wm** in your display manager, in [Kusanagi's login screen](kusanagi.md), or run
`s9wm-session` from a TTY. Put session environment (GPU driver variables, toolkit hints) in
`~/.config/s9wm/env` as `export NAME=value` lines; the session log is
`~/.local/state/s9wm/session.log`.

Next: [Quick start](quick-start.md), then [set up Kusanagi](kusanagi.md).

---

## NixOS

The repository provides a Flake with a NixOS module.

1. **Add flake input**

   ```nix
   # flake.nix
   {
     inputs = {
       nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
       s9wm = {
         url = "github:sigks19x/s9wm";
         inputs.nixpkgs.follows = "nixpkgs";
       };
       # other inputs ...
     };
   }
   ```

2. **Import the NixOS module**

   **Option A — Import in `configuration.nix`:**

   ```nix
   # configuration.nix (or any other file that you import)
   {inputs, ...}: {
     imports = [
       inputs.s9wm.nixosModules.s9wm
       # .. other imports ...
     ];

     # ...
   }
   ```

   **Option B — Import directly in flake:**

   ```nix
   # flake.nix
   {
     # ...

     outputs = { self, nixpkgs, s9wm, ...}@inputs: let
       inherit (nixpkgs) lib;
       # ...
     in {
       nixosConfigurations.YourHostName = lib.nixosSystem {
         modules = [
           s9wm.nixosModules.s9wm # or inputs.s9wm.nixosModules.s9wm
           # other imports ...
         ];
       };
     }
   }
   ```

3. **Enable the module**

   ```nix
   # configuration.nix (or any other file that you import)
   {
     programs.s9wm.enable = true;
   }
   ```

4. **Start s9wm on login**

   The following are common examples. Refer to the official NixOS documentation for full configuration options.

   **Option A — greetd:** Autologin on first start; login screen after logout.

   ```nix
   services.greetd = {
     enable = true;
     settings = {
       initial_session = {
         command = "s9wm";
         user = "your-username"; # auto-login on first start, no password required
       };
       default_session = {
         command = "${pkgs.greetd.tuigreet}/bin/tuigreet --cmd s9wm";
         user = "greeter";
       };
     };
   };
   ```

   **Option B — Display manager autologin:** Autologin via an existing display manager (e.g. SDDM, GDM). [`addLoginEntry`](/docs/nix-options#addloginentry) (default: `true`) automatically registers s9wm as a session.

   ```nix
   services.displayManager = {
     defaultSession = "s9wm"; # derived from s9wm.desktop filename
     autoLogin = {
       enable = true;
       user = "your-username";
     };
   };
   ```

   **Option C — getty autologin:** No login screen, boots directly into s9wm on TTY1.

   For bash/zsh:

   ```nix
   services.getty.autologinUser = "your-username";

   environment.loginShellInit = ''
     [ "$(tty)" = /dev/tty1 ] && exec s9wm
   '';
   ```

   For fish:

   ```nix
   services.getty.autologinUser = "your-username";

   programs.fish.loginShellInit = ''
     if test (tty) = /dev/tty1
         exec s9wm
     end
   '';
   ```

5. **All available options**

   See [Nix Module Options](/docs/nix-options) for the full list of NixOS and Home Manager options.
