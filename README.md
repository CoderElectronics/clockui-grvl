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

## Cross-compiling for the Pi Zero

Both targets are built in a Linux container on the Mac, with Apple's [`container`](https://github.com/apple/container)
tool (`brew install container`, macOS 26 on Apple silicon). The image is made from `scripts/containers/Containerfile`. It has
Debian bookworm with clang, CMake and Ninja, and a Raspbian bookworm sysroot in `/opt/sysroot-armv6`. The first run of
`container-start` may ask to install the recommended kernel.

```
just container-start
just image
just build-armv6      # Pi Zero, Zero W (and every 32-bit Raspberry Pi OS): build-armv6/clockui
just build-arm64      # Pi Zero 2 W with 64-bit Raspberry Pi OS: build-arm64/clockui
just package armv6    # build/clockui-grvl-armv6.zip, which unzips to clockui-grvl-armv6/ with the executable, romfs/ and platform.json
```

- `armv6` is cross compiled by clang against the sysroot (`scripts/armv6-rpi.cmake`: ARM1176, VFPv2, hard float,
  no NEON, because the Zero has none). Debian's own armhf packages are ARMv7 and would crash on a Zero. It also runs on
  a Zero 2 W with 32-bit Raspberry Pi OS, but the arm64 build is faster there.
- `arm64` is the container's own architecture, so it is a native build and not a cross compile.
- The container gets 6 GB of RAM and 8 CPUs (`container_run` in the `justfile`). With the default 1 GB the
  nlohmann/json files swap and the build does not finish.
- The packages are large because `romfs/sounds` holds about 225 MB of mp3 files.

On the Pi, install SDL2 (`sudo apt install libsdl2-2.0-0`), enable `dtoverlay=vc4-kms-v3d` in `/boot/firmware/config.txt`
(the default in Raspberry Pi OS), unzip, and run it from the console as in "Running" below. Other libraries are loaded at
run time, such as `libasound2` for sound.

The armv6 build was checked to be ARMv6 code (`readelf -A`) and to start and load all screens in QEMU with an ARM1176
CPU. It has not been run on a real Pi yet, so the KMS/DRM display path is untested.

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
- The mouse cursor is hidden. Set `CLOCKUI_CURSOR=1` to show it again. `just run` does.

On a Linux console without X11 or Wayland, select the KMS/DRM video driver:

```
SDL_VIDEODRIVER=kmsdrm build/clockui
```

The UI is laid out for 720x720 and is stretched to the display on KMS/DRM.

Touch screens work on KMS/DRM. SDL 2.32 reports touches there as finger events without a window, so it makes no mouse
events from them and grvl, which only reads the mouse, would see nothing. `TouchApp` in `src/main.cpp` uses the finger
as the pointer, and goes back to the mouse once a real mouse moves or clicks. The Waveshare 4inch DPI LCD (C) works
this way.

grvl is patched when it is fetched (`scripts/patches/grvl-scroll.patch`, applied by `scripts/patches/apply_patch.cmake`). A fling of a
scrolling list is timed by the clock and not by the frame rate. Without this a list keeps scrolling far after the
finger is lifted on a slow device such as the Pi Zero. `flingDeceleration` and `fastestFling` in the patch set how far it
coasts.

## Sound

JavaScript can play every `.wav`, `.mp3` and `.flac` in `romfs/sounds`, by file name without the extension: `PlaySound`,
`FadeInSound`, `FadeOutSound`, `SetSoundVolume` and `StopSound`, see `src/sound.h`. The AirPlay button of the music page
fades the music out and calls `AirPlayEnable()` or `AirPlayDisable()`, which are the hooks in `src/airplay.cpp`. A `.wav` is decoded at start, so use it for short
effects, and the other two are streamed.

The four playlists of the music page play the files with their names: `relax.mp3`, `jazz.mp3`, `rain.mp3` and
`chimes.mp3`. The progress bar and the times follow the length of the file, the skip buttons go to its start and its
end, and the music stops at the end until play is pressed. A playlist without a file is silent, and is timed by its
first fake track instead. `scripts/gen_sounds.py` makes the click and the six alarm tones (`tone_*.wav`).

## Alarms

A card of the alarms page opens in the editor, as does `+ New alarm`: name, time (hold an arrow to repeat it), days,
tone (a tap plays it) and, for an existing alarm, delete, which asks for a second tap. An alarm rings in the minute it
is set to, on its days, or once if it has none. The `alarm_ring` screen shows while it rings, and the tone plays again
until Stop or Snooze (9 minutes) is pressed, or 5 minutes pass. Music that is playing fades out.

## Config file

The alarms and the settings (brightness, volume, alarm volume, button sound volume, the switches, time zone) are kept in a JSON file, read and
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
  in it is 0 to 100, and `{brightness_255}` is 0 to 255. With Night mode on, it is run with 30% from 22:00 to 06:00
  (or the day brightness if that is lower), and with the saved day brightness again at 06:00. Moving the slider at
  night only changes the brightness of that night.
- `shutdown.command` is run by the Shut down button at the bottom of the settings, which asks for a second tap. The
  config is saved, AirPlay is stopped (its stop command is run as well when the program ends in any other way while
  AirPlay is on), and then the command is run. Without a command the button just ends the program.
- `networkmanager.enabled` is a switch for the Wi-Fi backend in `src/network.cpp`, which drives `nmcli`. Leave it `false`
  (the default) on macOS: the Wi-Fi calls then do nothing and `NetworkAvailable()` is false. JavaScript gets
  `NetworkRefresh`, `NetworkConnect`, `NetworkSetWifi` and `NetworkState`, see `src/network.h`, which the Wi-Fi page uses.
  When it is off the page lists no networks and says that Wi-Fi is not available.

The commands are run by `sh -c` on a thread of their own, so a slow one does not hold up the UI, and a failure is
logged to stderr.

## License

The source code for this project is licensed under [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0),
and the fonts are licensed under [SIL Open Font License 1.1](https://openfontlicense.org).
