---
title: IPC
description: Control s9wm programmatically using s9msg.
---

# s9msg(1) - User Manual

`s9msg` is the command-line interface for the S9wm compositor's Inter-Process Communication (IPC) system. It allows users and scripts to query the state of the compositor or subscribe to real-time events.

## SYNOPSIS
`s9msg <command> [arguments...]`

## DESCRIPTION
`s9msg` acts as a client that connects to the S9wm compositor via a Unix domain socket defined by the `S9WM_INSTANCE_SIGNATURE` environment variable. It supports two primary modes of operation:
1. **One-shot Request (`get`)**: Sends a query to the compositor, receives a single JSON response, and terminates.
2. **Persistent Stream (`watch`)**: Subscribes to a specific state, receiving continuous JSON updates whenever that state changes.

## ENVIRONMENT VARIABLES
* **`S9WM_INSTANCE_SIGNATURE`**: Must be set to the path of the Unix socket created by the running S9wm instance. This is typically handled automatically when running `s9msg` from within a terminal spawned by the compositor.

## COMMANDS

### GET (One-Shot Queries)
| Command | Description |
| :--- | :--- |
| `get version` | Returns the current version of the compositor. |
| `get cursorpos` | Returns the global pointer position (`x`, `y`) and the monitor under it. |
| `get lock` | Returns `{"locked": bool, "locker": bool}`. `locked` stays true when the locker crashes; `locker` says whether a lock client still holds the session (a new one may then take over). |
| `get keymode` | Returns the current active keyboard mode (e.g., normal, insert). |
| `get keyboardlayout` | Returns the active XKB layout (abbreviated). |
| `get monitor <name>` | Returns full JSON details for a specific monitor. |
| `get focusing-client` | Returns full JSON details for the client currently in focus. |
| `get client <id>` | Returns full JSON details for a client with the given ID. |
| `get tag <mon> <idx>` | Queries status of a specific tag on a monitor. |
| `get tags <mon>` | Returns a JSON object containing the status of all tags on a monitor. |
| `get all-clients` | Returns a JSON array of all active clients. |
| `get all-monitors` | Returns a JSON array of all connected monitors. |
| `get all-devices` | Returns a JSON array of all physical input devices, grouped by libinput device group (`name`, `types`, `identifier`, `vendor`, `product`, `interfaces`, `matched`). |
| `get all-layers` | Returns a JSON array of all open layer surfaces (`monitor`, `layer`, `name`). |
| `get all-tags` | Returns a JSON object containing the status of all tags. |
| `get last_open_surface [<mon>]` | Returns the last focused surface name for a monitor,if the mon not set, it will get current monitor. |

*Example:*
```bash
s9msg get monitor eDP-1
s9msg get all-clients
s9msg get all-monitors
s9msg get all-devices
s9msg get all-layers
s9msg get cursorpos
```

### WATCH (Event Subscription)
Subscribes the client to real-time updates. When the state changes, the server pushes a new JSON object to the output stream.

* `watch monitor <name>`
* `watch focusing-client`
* `watch client <id>`
* `watch tags <mon_name>`
* `watch all-monitors`
* `watch all-tags`
* `watch all-clients`
* `watch all-devices` — streams the last input device (`name`, `type`) that triggered an event
* `watch keymode`
* `watch keyboardlayout`
* `watch last_open_surface [<mon_name>]`

*Example:*
```bash
# watch all monitors
s9msg watch all-monitors
# watch all tags
s9msg watch all-tags
```

### DISPATCH
Allows sending commands to the compositor to alter its state.
* `dispatch <func_name>,[args...] [client,<id>]`

*Example:* 
```bash   
# operate specific client by id
s9msg dispatch exchange_client,left client,375
# operate current client
s9msg dispatch exchange_client,left
````
