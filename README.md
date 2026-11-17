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

The fonts, images and XML are read from `romfs/` in the source tree, so edits to them show up on the next start
without rebuilding. Pass a directory to use another copy.

- Mouse and keyboard work as expected. The mouse wheel and the arrow, Page Up/Down, Home and End keys scroll.
- `Esc` quits. On a framebuffer there is no window to close.

On a Linux console without X11 or Wayland, select the KMS/DRM video driver:

```
SDL_VIDEODRIVER=kmsdrm build/clockui
```

The UI is laid out for 720x720 and is stretched to the display on KMS/DRM.

## Sound

JavaScript can play every `.wav`, `.mp3` and `.flac` in `romfs/sounds`, by file name without the extension: `PlaySound`,
`FadeInSound`, `SetSoundVolume` and `StopSound`, see `src/sound.h`. A `.wav` is decoded at start, so use it for short
effects, and the other two are streamed.

The four playlists of the music page play the files with their names: `morning.mp3`, `focus.mp3`, `jazz.mp3` and
`chill.mp3`. The progress bar and the times follow the length of the file, the skip buttons go to its start and its
end, and the music stops at the end until play is pressed. A playlist without a file is silent, and is timed by its
first fake track instead. `scripts/gen_sounds.py` makes the click and the alarm.

## License

The source code for this project is licensed under [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0),
and the fonts are licensed under [SIL Open Font License 1.1](https://openfontlicense.org).
