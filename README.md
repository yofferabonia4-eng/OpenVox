# OpenVox

A free, open-source vocal chain plugin (VST3 / AU / Standalone) built with [JUCE](https://juce.com).
One window, the whole vocal chain in a sensible order, plus presets and a text box to describe the sound you want.

Original code. Inspired by the "all-in-one vocal chain" concept; it is **not affiliated with, derived from, or a copy of any commercial plugin**.
Preset names are generic on purpose.

## Signal chain

Gate → Low-cut + 3-band EQ → Compressor (+makeup) → De-esser → Drive (tanh saturation) →
Double (stereo doubler) → Chorus → Delay (filtered feedback) → Reverb → Output gain → Limiter

## Text prompt ("describe the sound")

Type words like `dark wide gritty reverb` or `tight bright dry` and press **Build**.
It's an offline keyword mapper (no AI, no network): each keyword nudges a few parameters from the current settings.
See `OpenVoxAudioProcessor::applyPrompt` to add your own words.

## Build

Requires CMake 3.22+ and a C++17 compiler. JUCE is downloaded automatically.

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Output: `build/OpenVox_artefacts/Release/` (VST3, Standalone, and AU on macOS).
Copy the `.vst3` to `C:\Program Files\Common Files\VST3` (Windows) or `/Library/Audio/Plug-Ins/VST3` (macOS), then rescan in your DAW.

Linux needs: `libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libgl1-mesa-dev`.

No Mac/Windows machine? Push to GitHub: the included Actions workflow builds all three OSes and uploads the plugins as artifacts.

## Roadmap / ideas

- Pitch correction ("Tune"): pitch detection (YIN) + PSOLA or phase-vocoder shifting
- "Haze" module, drag-to-reorder rack, bypass per module
- Real true-peak limiter (lookahead + oversampling)
- Smarter prompt: optional local LLM or API call that returns parameter JSON
- Parameter smoothing everywhere, undo/A-B compare, preset save/load files
- Run `pluginval` (strictness 5+) in CI

## License

JUCE is dual-licensed (GPLv3 / commercial), so distributing this under **GPLv3** is the simplest option.
Add a `LICENSE` file with the GPLv3 text from https://www.gnu.org/licenses/gpl-3.0.txt before publishing.
