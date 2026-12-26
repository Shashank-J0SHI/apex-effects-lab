# Effects Lab

Runs the lighting effects that shipped with Apex Light 2.0.3 on simulated LEDs.

## Safety rule

Effects write colors to `src/SimController`, which only stores them in memory.
`src/BarOutput` is the one file that can reach hardware, and only the Apex
SAL-061 bars:

- it is off each time the app starts, until "Send to bars" is ticked;
- it checks the USB ID, both device names and the report size before writing;
- it does not start, and stops, while Apex Light or OpenRGB is running;
- it never sends a frame above 90% of full white (the slider starts at 10%);
- it stops at the first failed write, and sends black before it stops normally.

Keep device code in that file. Do not add libusb, i2c/SMBus or OpenRGB's
`Controllers/` to this project.

Two kinds of effect do read from the PC once started: audio effects listen to
the selected sound device, and Ambient captures the screen. Neither is saved or
sent anywhere by this app.

## Build and run

    build.bat                                   needs Qt 6.9.2 and VS 2022 Build Tools
    build\EffectsLab.exe                        open the app
    build\EffectsLab.exe --selftest report.txt  run every effect and write a report
    build\EffectsLab.exe --safetytest report.txt  power and flashing of every effect, nothing is sent
    build\EffectsLab.exe --switchtest           click through every effect twice
    build\EffectsLab.exe --bars 10 RainbowWave  play on the REAL bars for 10 s, then exit
    build\EffectsLab.exe --screenshot out.png RainbowWave

Settings and saved presets go in `%LOCALAPPDATA%\ApexEffectsLab`, not in
OpenRGB's folder.

## The window

- **Left:** the effect list. Search also looks in the descriptions, which are in
  `src/EffectInfo.cpp`. Starred effects are listed first.
- **Middle:** a preview of the bars beside a monitor, "Send to bars", the power
  limit, and the raw packets under "Technical details".
- **Right:** the effect's settings, with Reset and Presets.

`src/Memory` keeps favorites, the last effect and each effect's settings. The
power limit and "Send to bars" are not kept: they start at 10% and off.

    python tests\compare_captures.py            compare with recordings of Apex Light

## Apex SAL-061 bars

`src/BarProtocol` builds the packets the bars use: 50 LEDs, green-red-blue
order, three color packets and one "show" packet per frame, each with a CRC-8.
The window shows them live, and `src/BarOutput` sends them if you ask it to.

`tests/compare_captures.py` reads the recordings in `../usb-capture/clips` and
checks that the packets are identical to Apex Light's, and that Single Color,
Lights Off, Breathing and Rainbow Wave produce the same colors.

The bar power limit (10% of full white by default, 90% at most) dims a whole frame evenly
when its total is too high. Apex Light has no such limit. The label on the bars
says 5 V / 10 W.

## Where the code comes from

| Folder | Source |
|---|---|
| `effects/` | OpenRGB Effects Plugin, commit 64928a4 |
| `openrgb/` | OpenRGB, commit efb0857: interface and color helpers only |
| `third_party/` | QCodeEditor, SimplexNoise, Lua 5.4.8 |
| `src/` | Written for this project |

The public plugin has 58 of the effects Apex Light shipped. Skydimo may have
modified its copies, so details can differ from the installed app. `src/effects`
has new versions of the other three, SingleColor, LightsOff and the Lua script
effect. They were written after reading the decompiled originals to match their
behavior and script API, but no decompiled code was copied in.

`effects/EffectManager` differs from upstream: its thread list is now locked,
because effect threads read it while the UI changes it.

## Audio effect colors

Nine audio effects have a "Color mode" from `src/effects/AudioColorOptions`:
effect default, my colors, or random colors that change every few seconds.
Audio Bubbles uses its own color picker instead of "My colors". Swirl Circles
Audio is unchanged; it already had two colors and a Random option.

The self-test feeds these effects a made-up signal (`AudioSignalProcessor::test_signal`)
and checks the colors that reach the LEDs.

## Our own effects

- **Flame** (`src/effects/Flame`): the Audio VU Meter upside down, so it rises
  from the bottom. It starts with red, orange and
  yellow, and shares the VU Meter's code.
- **Audio Lightning** (`src/effects/AudioLightning`): inspired by Lightning. A
  bolt runs down one bar on each beat, or both on hard beats. It strikes at most
  3 times a second unless you raise that.
- **Audio Mashup** (`src/effects/AudioMashup`): shows VU Meter (random colors),
  Party, Flame, white lightning and colored lightning in turn. One at a time,
  with clean cuts, never mixed.
  - `MusicEars.h` splits the plain sound into bass, claps, treble and melody, and
    compares each with its own last seconds, so the volume of the player does not
    matter. The other audio effects use the upstream analysis, which hears quiet
    music as silence; raise Amplitude in their audio settings for that.
  - `BeatClock.h` finds the tempo with autocorrelation and counts the beats. It
    can mishear a tempo as half, double or one and a half times.
  - `MashupDirector.h` cuts when a new part of the song begins, at drops and
    breaks, or on a bar after "Scene length". It picks the effect that fits the
    sound, and favors those that have waited longest.
  - `FlashGuard.h` checks the finished picture and holds back light that would
    flash more than 3 times a second.
  - `--playfile in.f32 out.txt` runs it on a recording and writes every frame.
    `--listen SECONDS out.txt` writes what it hears as numbers, without keeping
    any sound. `--selftest report.txt sound` runs only its checks.

## Screen capture

Ambient copies the screen with DirectX and shrinks it on the graphics card
(`effects/ScreenCapturer/windows/DxScreenGrabber`, written for this project).
It falls back to the upstream GDI method when DirectX is not available, for
example on rotated screens. Its "Speed mode"
sets the capture rate and smoothness together: 30, 45 (default) or 60 images a
second. `--capturebench out.txt` compares the two.

"Follow flashes" lets large, sudden changes skip the smoothing. The bar power
limit also hides flashes: every frame above it is dimmed to the same total. To
keep flashes visible, raise the limit and lower the effect's Brightness instead.

## Adding an effect

Add a one-line description to `src/EffectInfo.cpp`; the self-test checks for it.

Copy `src/effects/BasicEffects` as a starting point: subclass `RGBEffect`, add
`EFFECT_REGISTERER`, and set colors in `StepEffect`. New files under `src/` are
picked up by `build.bat`. For quick experiments, use the Lua Script effect.

## License

GPL-2.0-or-later, as inherited from OpenRGB. If you share builds, share the
source too.
