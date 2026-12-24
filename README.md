# Qbot

A VST3 plug-in for Cubase with four robots: EQ, compressor, glue (warmth, stereo, short room) and a master chain with limiter and loudness meter.

## Install on Windows

1. Open the Actions tab, pick the newest green run and download `Qbot-Windows` (you need to be signed in to GitHub).
2. Unzip it and close Cubase.
3. Copy the whole `Qbot.vst3` folder to `C:\Program Files\Common Files\VST3`.
4. Start Cubase. Qbot is under the EQ effects.

## Build it yourself

- Mac: run `./build_mac.sh`. It builds for Apple Silicon and Intel and installs to `~/Library/Audio/Plug-Ins/VST3`.
- Windows: run `build_windows.bat`. It needs Visual Studio with "Desktop development with C++", and CMake.

## Where things are

- `Source/Dsp.h`: EQ filters. `Source/Master.h`: compressor, glue, limiter, loudness.
- `Source/Ask.h`: how Ask Qbot decides what sounds wrong.
- `Source/Presets.h`: all 120 presets, one line each.
- `Source/Look.h`: the four colour schemes, the robot drawing and the font.
- `Tools/make_font.py`: draws the Qbot Vector typeface into `Assets/`.
- `Tests/Tests.cpp`: configure with `-DQBOT_TESTS=ON`, then run `QbotTests audio` or `QbotTests mouse`.

## Licence

Qbot is free software under the GNU Affero General Public License, version 3. The full text is in `LICENSE`. It is built with [JUCE](https://juce.com) 9.0.7, used here under the same licence.

VST is a trademark of Steinberg Media Technologies GmbH. Cubase is a Steinberg product; this project is not connected with Steinberg.
