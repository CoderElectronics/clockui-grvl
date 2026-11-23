#ifndef CLOCKUI_PLATFORM_H
#define CLOCKUI_PLATFORM_H

#include <filesystem>

/*
 * What is particular to the device the clock runs on, in platform.json next to the executable. A missing file
 * means that nothing is run and NetworkManager is off. Every part is optional:
 *
 *   {
 *     "airplay": {
 *       "start_command": "systemctl start shairport-sync",
 *       "stop_command": "systemctl stop shairport-sync"
 *     },
 *     "brightness": {
 *       "command": "brightnessctl set {brightness}%"
 *     },
 *     "shutdown": {
 *       "command": "systemctl poweroff"
 *     },
 *     "networkmanager": { "enabled": true }
 *   }
 *
 * The commands are run by `sh -c`, one after the other on a thread of their own, so that a slow one does not
 * hold up the UI. Their output goes to the output of the program, and a failure is logged.
 *
 * The brightness command is run when the brightness changes, with these placeholders filled in. They are always
 * whole numbers, so there is nothing to quote:
 *
 *   {brightness}        0 to 100
 *   {brightness_255}    0 to 255
 *
 * A change that comes while an earlier one waits to be run replaces it, so dragging the slider runs the command
 * for the values it can keep up with, and the last one always.
 *
 * These are added to JavaScript:
 *
 *   SetBrightness(percent)       runs the brightness command
 *   ShutdownDevice()             the Shut down button of the settings, see platform_request_shutdown()
 *   NetworkManagerEnabled()      the flag of "networkmanager"
 *
 * The airplay commands are run by airplay_enable() and airplay_disable(), see airplay.h.
 */
void platform_init(const std::filesystem::path &file);

/* $CLOCKUI_PLATFORM, else platform.json in the folder of the executable */
std::filesystem::path platform_default_path();

void platform_run_airplay(bool start);
void platform_set_brightness(int percent);
bool platform_networkmanager_enabled();

/*
 * Ends the program, which then runs the shutdown command: platform_shutdown() queues it behind everything
 * that main() does on the way out, the stop of AirPlay for one, and waits for it. Without a shutdown command the
 * program just ends.
 */
void platform_request_shutdown();

/* Runs what is still waiting, and stops the thread */
void platform_shutdown();

#endif /* CLOCKUI_PLATFORM_H */
