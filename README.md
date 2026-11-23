# Simplified ClockUI with Antmicro GRVL

Simplified alternative to ClockUI for square displays, using [GRVL](https://github.com/antmicro/grvl) and SDL2.
It runs in a window on macOS and Linux for development, and full screen on a Linux framebuffer (KMS/DRM).

## Building

You need CMake, Ninja, [just](https://github.com/casey/just), and SDL2 (`brew install sdl2`, or `apt install libsdl2-dev`).
The first build downloads grvl and its dependencies, so it needs network access.

```
just build
just clean
```

## Running

```
build/clockui [romfs_dir]
```

The fonts, images, sounds and XML are read from the `romfs` folder next to the executable. In the build folder that
is a link to `romfs/` of the source tree, made by the build, so edits show up on the next start without rebuilding. To
deploy, copy the executable and a real copy of `romfs` to the same place (`config.json` and `platform.json` go there
too). Pass a directory to use another one.

- Mouse and keyboard work as expected. The mouse wheel and the arrow, Page Up/Down, Home and End keys scroll.
- `Esc` quits. On a framebuffer there is no window to close.

On a Linux console without X11 or Wayland, select the KMS/DRM video driver:

```
SDL_VIDEODRIVER=kmsdrm build/clockui
```

The UI is laid out for 720x720 and is stretched to the display on KMS/DRM.

## Sound

JavaScript can play every `.wav`, `.mp3` and `.flac` in `romfs/sounds`, by file name without the extension: `PlaySound`,
`FadeInSound`, `FadeOutSound`, `SetSoundVolume` and `StopSound`, see `src/sound.h`. The AirPlay button of the music page
fades the music out and calls `AirPlayEnable()` or `AirPlayDisable()`, which are the hooks in `src/airplay.cpp`. A `.wav` is decoded at start, so use it for short
effects, and the other two are streamed.

The four playlists of the music page play the files with their names: `relax.mp3`, `jazz.mp3`, `rain.mp3` and
`chimes.mp3`. The progress bar and the times follow the length of the file, the skip buttons go to its start and its
end, and the music stops at the end until play is pressed. A playlist without a file is silent, and is timed by its
first fake track instead. `scripts/gen_sounds.py` makes the click and the five alarm tones (`tone_*.wav`).

## Alarms

A card of the alarms page opens in the editor, as does `+ New alarm`: name, time (hold an arrow to repeat it), days,
tone (a tap plays it) and, for an existing alarm, delete, which asks for a second tap. An alarm rings in the minute it
is set to, on its days, or once if it has none. The `alarm_ring` screen shows while it rings, and the tone plays again
until Stop or Snooze (9 minutes) is pressed, or 5 minutes pass. Music that is playing fades out.

## Config file

The alarms and the settings (brightness, volume, alarm volume, the switches, time zone) are kept in a JSON file, read and
written with [nlohmann/json](https://github.com/nlohmann/json) in `src/config.cpp`. The Wi-Fi switch and the networks
are not kept. It is `config.json` in the folder of the executable (`build/config.json` for a normal build), or the file that
`$CLOCKUI_CONFIG` names, and it is made when the first change is saved. `callbacks.js` loads it when the clock
starts, checks every value (one that is wrong keeps its default, and a file that is not JSON is ignored), and saves a
second after the last change and when the program ends. Delete the file to go back to the defaults.

## Platform file

`platform.json`, next to the executable (or the file that `$CLOCKUI_PLATFORM` names), says what is particular to the
device. See `platform.example.json` to start from, and `src/platform.h` for the details. Every part is optional, and
without the file nothing is run:

- `airplay.start_command` and `airplay.stop_command` are run when the AirPlay button is switched on and off.
- `brightness.command` is run when the brightness changes, and once at start-up with the saved value. `{brightness}`
  in it is 0 to 100, and `{brightness_255}` is 0 to 255.
- `shutdown.command` is run by the Shut down button at the bottom of the settings, which asks for a second tap. The
  config is saved, AirPlay is stopped (its stop command is run as well when the program ends in any other way while
  AirPlay is on), and then the command is run. Without a command the button just ends the program.
- `networkmanager.enabled` is a switch for the Wi-Fi backend in `src/network.cpp`, which drives `nmcli`. Leave it `false`
  (the default) on macOS: the Wi-Fi calls then do nothing and `NetworkAvailable()` is false. JavaScript gets
  `NetworkRefresh`, `NetworkConnect`, `NetworkSetWifi` and `NetworkState`, see `src/network.h`. The Wi-Fi page is still the
  simulated one until `callbacks.js` uses them.

The commands are run by `sh -c` on a thread of their own, so a slow one does not hold up the UI, and a failure is
logged to stderr.

## License

The source code for this project is licensed under [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0),
and the fonts are licensed under [SIL Open Font License 1.1](https://openfontlicense.org).
