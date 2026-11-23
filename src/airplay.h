#ifndef CLOCKUI_AIRPLAY_H
#define CLOCKUI_AIRPLAY_H

/*
 * The backend of the AirPlay switch on the music page. callbacks.js calls these from JavaScript when the
 * switch changes:
 *
 *   AirPlayEnable()     the clock becomes an AirPlay receiver
 *   AirPlayDisable()    the clock stops being one
 *
 * They are also plain C++ functions, airplay_enable() and airplay_disable(). They keep the state and run the
 * start_command and the stop_command of platform.json, see platform.h, which is what starts and stops the receiver.
 */
void airplay_init();
void airplay_enable();
void airplay_disable();
bool airplay_is_enabled();

#endif /* CLOCKUI_AIRPLAY_H */
