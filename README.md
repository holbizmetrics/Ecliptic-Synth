# Ecliptic

A VST3 synthesizer built from real solar-system data. Pick a world, and its rotation, orbit and atmosphere shape the sound.

Ecliptic is **sonification**, not fake "space recordings". Every data-driven value comes from a measurable property of a body, and the plugin shows how it was scaled, for example `Haumea spin P = 3.92 h | 2^22 / P = 297.6 Hz`. The readout keeps that octave-shifted data frequency separate from the final pitch you hear after quantizing, resonance lock, detune or transpose. Where a mapping is a design choice rather than a measurement, the plugin says so.

## How a period becomes a pitch

A rotation or orbit period gives a physical frequency `f = 1 / period`. Ecliptic shifts it up by whole octaves:

```
f_audio = f x 2^n
```

**What octave shifting preserves depends on whether the shift is shared.**

- If each body gets its own `n` (so each lands in the 200-400 Hz browsing window), you keep **pitch classes**: intervals modulo octaves. The literal frequency ratio between two bodies changes by a power of two.
- If both voices share **one** `n`, the measured frequency ratio survives exactly.

That distinction is built into the three pitch modes.

## Pitch modes (two voices, A and B)

| Mode | How it maps | What you hear |
| --- | --- | --- |
| **Playable** | Each voice shifted on its own into 200-400 Hz, then quantized to semitones | Note names kept, measured ratio not. Good for browsing worlds. |
| **Raw ratio** | One shared octave shift (the lower voice lands in 200-400 Hz), no quantizing | The measured ratio, exactly |
| **Resonance lock** | Like raw ratio, but voice B snaps to the idealized resonance (for example 3:2); A stays measured | The idealized interval |

With **key transpose** on, the last held key moves both voices together and keeps their ratio. C4 plays the data pitch.

### The first demo: Pluto : Neptune

Pluto orbits twice for every three Neptune orbits, a 2:3 resonance. The measured ratio is not exactly 3:2.

| Mode | A (Pluto) | B (Neptune) | B/A |
| --- | --- | --- | --- |
| Raw ratio | 281.0 Hz | 422.8 Hz | 1.5045, a fifth about 5.2 cents wide |
| Resonance lock | 281.0 Hz | 421.6 Hz | exactly 1.5 |
| Playable | 277.2 Hz | 207.7 Hz | a fourth: separate shifts invert the interval |

Switch from raw ratio to lock and you hear the fifth snap into tune. With saw waves, the raw fifth beats at about 2.5 Hz and the beating stops when it locks.

## Measured versus designed

| Mapping | Kind |
| --- | --- |
| Period to frequency, octave shift | Measured data, transparent scaling |
| Raw ratio between two bodies | Measured |
| Resonance lock (3:2) | Idealized from a known resonance |
| Quantizing (Playable) | Design choice |
| Inclination detune, up to 50 cents at 90 deg (Playable only) | Design choice: no physical basis |

## Status

| Phase | Scope |
| --- | --- |
| 1 | Skeleton, parameters, body database, voice A ✅ |
| 2 | **v1:** voices A and B, three pitch modes, key transpose, mapping readout, presets ✅ |
| 3 | Atmosphere stage: pressure and gas-mix filtering, distance, Mars dispersion, ground resonator |
| 4 | Orbit-view UI built around the mapping readout |
| 5 | Light-curve modulators and mod matrix |
| 6 | Data wavetables and granular engine (plasma-wave recordings), only if v1 earns them |
| 7 | Ship checks: CPU profiling, pluginval, licence manifest |

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Building

Requirements: CMake 3.22+ and a C++20 compiler. JUCE 9.0.6 and Catch2 3.9.1 are fetched automatically.

```bash
# Plugin (VST3 + Standalone) and the smoke test
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release

# Unit tests only (no JUCE needed, fast)
cmake -S . -B build-tests -DECLIPTIC_BUILD_PLUGIN=OFF
cmake --build build-tests
ctest --test-dir build-tests

# Smoke test: runs the real processor and checks the rendered tones.
# The optional argument writes a demo WAV (raw ratio, then 3:2 lock).
./build/EclipticSmokeTest_artefacts/Release/EclipticSmokeTest demo.wav
```

On Linux, JUCE also needs: `libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libxi-dev libgl1-mesa-dev`.

Output: `build/Ecliptic_artefacts/<Config>/VST3/Ecliptic.vst3`. Copy it to your VST3 folder (on Windows, `C:\Program Files\Common Files\VST3`) and rescan in your DAW.

## Repository layout

```
Source/            plugin code (PitchMath.h is pure C++ and unit-tested)
data/bodies.json   body database, embedded into the plugin at build time
tests/             Catch2 unit tests and the headless smoke test
tools/pipeline/    Python data tools (validation now, asset fetching later)
docs/              architecture notes
```

## Data

The starter values in `data/bodies.json` are **approximate** and marked `"approximate": true`. Before release, each body is to be checked against NASA NSSDCA fact sheets and JPL Solar System Dynamics, with sources recorded per body.

Audio assets (plasma-wave recordings and similar) will be fetched by the pipeline and are never committed to git.

## Licence

Not chosen yet.
