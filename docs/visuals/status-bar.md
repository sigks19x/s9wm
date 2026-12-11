---
title: Status Bar
---



### Installation


```sh
```

Or build from source:

```sh
meson setup build -Dprefix=/usr
ninja -C build
sudo ninja -C build install
```

### Usage


```ini
```


---

## Waybar Module Configuration

### `config.jsonc`

Add the following to your Waybar configuration:

```jsonc
{
  "modules-left": [
    "s9wm/workspaces",
    "s9wm/layout",
    "s9wm/window"
  ],
  "modules-right": [
    "s9wm/language",
    "s9wm/keymode",
  ],
  "s9wm/workspaces": {
      "format": "{icon}",
      "hide-empty": true,
      "on-click": "activate",
      "on-click-right": "toggle",
      "overview-label": "OVERVIEW",
  },
  "s9wm/keymode": {
  	"format": "{}",
  	// "format-default": " Default",
    // "format-test": " Test",
  },
  "s9wm/window": {
    "format": "{}",
	  "icon-size": 20
  },
  "s9wm/layout": {
      "format": "{}",
      // "format-S": "Scroller",
      // "format-T": "Tile",
  },
  "s9wm/language": {
  "format": "{short}",
  },
}
```

## Styling Example

You can style the tags using standard CSS in `style.css`.

### `style.css`

```css
#workspaces {
  border-color: #c9b890;
  background: rgba(40, 40, 40, 0.76);
}

#workspaces button {
  background: none;
  color: #ddca9e;
}

#workspaces button.hidden {
  color: #9e906f;
  background-color: transparent;
}

#workspaces button.visible {
  color: #ddca9e;
}

#workspaces button:hover {
  color: #d79921;
}

#workspaces button.active {
  background-color: #ddca9e;
  color: #282828;
}

#workspaces button.urgent {
  background-color: #ef5e5e;
  color: #282828;
}

#workspaces button.overview {
  background-color: #ef5e5e;
  color: #282828;
}

#window {
  background-color: #CA9297;
  color: #282828;
}

window#waybar.empty #window {
    background: none;
    margin: 0px;
    padding: 0px;
}

#layout {
  background-color: #CA9297;
  color: #282828;
}

#language {
  background-color: #CA9297;
  color: #282828;
}

#keymode {
  background-color: #CA9297;
  color: #282828;
}

```

## Complete Configuration Example

> **Tip:** For a complete desktop instead of a bar alone, use [Kusanagi](https://github.com/sigks19x/Kusanagi-Shell): see [Using s9wm with Kusanagi](/docs/kusanagi).
