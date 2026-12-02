# Ecliptic

A VST3 synthesizer built from real solar-system data. Pick a world, and its spin, orbit, tilt and air shape the sound.

Ecliptic is **sonification**, not fake "space recordings": every data-driven value comes from a measurable property of a body, and the plugin says how it was scaled.

## How a planet becomes a pitch

A body's rotation (or orbit) period gives a physical frequency `f = 1 / period`. Ecliptic shifts it up by whole octaves until it lands in an audible window:

```
f_audio = f × 2^n      (n chosen so f_audio lands in [200 Hz, 400 Hz))
```

Octave shifting keeps the ratios between bodies intact, so worlds keep their real relationships to each other.

| Body | Rotation | Tone | Octaves (2^n) |
| --- | --- | --- | --- |
| Haumea | 3.92 h | 297.6 Hz | 22 |
| Pluto / Charon | 6.39 d | 243.2 Hz | 27 |
| Eris | 15.8 d | 393.5 Hz | 29 |

Run `python tools/pipeline/validate_bodies.py` for the full table.

## Status

**Phase 1 (current):** project skeleton, parameter tree, embedded body database, one orbital oscillator (voice A) that drones the selected body's tone while any MIDI key is held. Generic JUCE editor.

| Phase | Scope |
| --- | --- |
| 1 | Skeleton, parameters, body database, voice A ✅ |
| 2 | Orbital oscillators: voice B, ratio lock (e.g. Neptune:Pluto 3:2), inclination |
| 3 | Atmosphere stage: pressure and gas-mix filtering, distance, Mars dispersion, ground resonator |
| 4 | Data wavetables and granular engine (plasma-wave recordings) |
| 5 | Light-curve modulators and mod matrix |
| 6 | Orbit-view UI, presets |
| 7 | Ship checks: CPU profiling, pluginval, licence manifest |

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Building

Requirements: CMake 3.22+, a C++20 compiler. JUCE 9.0.6 and Catch2 3.9.1 are fetched automatically.

```bash
# Plugin (VST3 + Standalone)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release

# Unit tests only (no JUCE needed, fast)
cmake -S . -B build-tests -DECLIPTIC_BUILD_PLUGIN=OFF
cmake --build build-tests
ctest --test-dir build-tests
```

On Linux, JUCE also needs: `libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libxi-dev libgl1-mesa-dev`.

Output: `build/Ecliptic_artefacts/<Config>/VST3/Ecliptic.vst3`. Copy it to your VST3 folder (on Windows, `C:\Program Files\Common Files\VST3`) and rescan in your DAW.

## Repository layout

```
Source/            plugin code (PitchMath.h is pure C++ and unit-tested)
data/bodies.json   body database, embedded into the plugin at build time
tests/             Catch2 unit tests
tools/pipeline/    Python data tools (validation now, asset fetching later)
docs/              architecture notes
```

## Data

The starter values in `data/bodies.json` are **approximate** and marked `"approximate": true`. Before release, each body is to be checked against NASA NSSDCA fact sheets and JPL Solar System Dynamics, with sources recorded per body.

Audio assets (plasma-wave recordings and similar) will be fetched by the pipeline and are never committed to git.

## Licence

Not chosen yet.
