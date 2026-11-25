#ifndef CLOCKUI_NETWORK_H
#define CLOCKUI_NETWORK_H

/*
 * The backend of the Wi-Fi page, on top of NetworkManager's `nmcli`. It only works when "networkmanager.enabled"
 * is true in platform.json, see platform.h. Otherwise (macOS, development) every call does nothing, and
 * NetworkAvailable() is false and the network list stays empty.
 *
 * Nothing blocks the UI: a call starts the work on a thread of its own, and JavaScript polls for the result.
 * Only one piece of work runs at a time, and a call that comes while one runs is ignored.
 *
 * These are added to JavaScript:
 *
 *   NetworkAvailable()               true when NetworkManager is in use
 *   NetworkRefresh(rescan)           reads the networks and the connection, asks for a new scan if rescan is true
 *   NetworkConnect(ssid, password)   joins a network, the password is "" for an open or a saved one
 *   NetworkSetWifi(on)               switches the Wi-Fi radio on or off
 *   NetworkState()                   a JSON string, use JSON.parse():
 *
 *     {
 *       "busy": false,               work is running
 *       "error": "",                 what the last work failed with, or ""
 *       "connected": { "ssid": "Home", "signal": 80, "level": 3, "ip": "192.168.1.42" },   or null
 *       "networks": [ { "ssid": "Home", "secured": true, "signal": 80, "level": 3, "connected": true, "saved": true } ]
 *     }
 *
 *   saved is true for a secured network that has a profile in NetworkManager: NetworkConnect(ssid, "") joins it with
 *   the password it keeps. A typed password replaces the profile.
 *   level is 1 (weak) to 3 (excellent), like the icons. The networks are sorted by signal.
 */
void network_init();

/* Waits for the work that runs */
void network_shutdown();

#endif /* CLOCKUI_NETWORK_H */
