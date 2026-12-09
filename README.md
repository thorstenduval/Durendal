# Durendal

A BREW 1.1 emulator for macOS. ARM/Thumb guest code runs on [Unicorn](https://www.unicorn-engine.org/); the BREW API is implemented in C++/Objective-C++ on top of Apple's Core frameworks (CoreGraphics, CoreText, ImageIO, AVFoundation, AppKit). Tested with JAMDAT Bowling.

## Features
- **Runtime**: guest memory map and heap, HLE trampolines, COM-style interface objects. Interface vtables are generated straight from the SDK headers (`tools/gen_vtables.py`), so slot order always matches the SDK.
- **BREW API**: IShell (timers, resources, prefs, prompts/message boxes), IDisplay, IImage (BMP/PNG/GIF/JPEG via ImageIO, magenta transparency), IFileMgr/IFile (sandboxed), ISoundPlayer/ISound (MIDI/MP3/WAV), IMenuCtl, ISoftKeyCtl, IStatic, ITextCtl (multi-tap entry), IGraphics, IDBMgr/IDatabase/IDBRecord (persistent record DBs), native-bitmap BitBlt, IHeap, ITAPI, and the full `AEEHelperFuncs` stdlib table.
- **Resources**: `.mif`/`.bar` parser, applet discovery from a `.mif`, `.mod` or folder.
- **UI**: window with LCD and clickable keypad, keyboard mapping, drag-and-drop, zoom 1–6×, smooth/nearest scaling, screen-size presets, pause, restart, 0.5–4× speed, mute, screenshots (file/clipboard), log window, API trace and call-count profiler, per-applet storage in `~/Library/Application Support/Durendal`.
- **Headless mode** with a deterministic virtual clock, scripted keys and screenshots, for testing.

## Build
Requires CMake, pkg-config, Unicorn 2 (e.g. `port install unicorn`) and the Xcode command line tools. A game must be laid out as `name.mif` beside a `name/` folder that holds its `.mod` (and optionally `name.bar`); otherwise Durendal refuses to load it and says what is missing. The BREW SDK is not included (it is Qualcomm's). The interface layouts are pre-generated in `src/Brew/Vtables.inc`, so you don't need it to build; if you have the SDK, put its headers in `brew11/extracted_headers/Inc` and the build regenerates them.

```bash
mkdir build && cd build
PKG_CONFIG_PATH=/opt/local/lib/pkgconfig cmake .. && make
./durendal "../jamdat bowling/bowling.mif"
```

## Keys
Arrows = d-pad, Return/Space = OK, Q/W = soft keys, Backspace = CLR, Esc = END, 0–9, `*`, `#`.

## Headless testing
```bash
./durendal --headless --mute --run-ms 24000 \
  --keys "9500:select,12500:select,14000:select" \
  --shot-at "20000:shot.png" "../jamdat bowling/bowling.mif"
```
`--keys`/`--shot-at` also work in the GUI. See `durendal --help`.

## License
MIT — see [LICENSE](LICENSE).

## Self-test applet
`tests/selftest/build.sh` builds a tiny ARM applet (needs `arm-none-eabi-gcc`) that checks IMenuCtl, ISoftKeyCtl, IStatic, ITextCtl (multi-tap entry), IGraphics, IDBMgr, IFile and native BitBlt; run it headless and expect a row of green squares.

`tests/ctltest/build.sh` does the same for the UI controls (menu, static text, text entry).

## Tested games
- **JAMDAT Bowling** (`.mif` + `bowling/bowling.mod` + `.bar`).
- **Siberian Strike: Episode I** (Gameloft, LG400 build): packed loader stub + `z.dat` + `res.pak`, no `.bar`. Extract the inner `3838.zip` into a `3838/` folder next to `3838.mif`. Runs, with the title screen, menus and gameplay; it blits RGB565 device bitmaps via `IDISPLAY_BitBlt` and draws into a 120×115 area.
