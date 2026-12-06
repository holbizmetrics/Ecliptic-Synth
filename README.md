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

With **key transpose** on, the last held key moves the voices, and C4 plays the data pitch. **Keys play** sets what moves:

- **Both voices (parallel):** the pair moves together and keeps its ratio. Every key plays the same interval.
- **A only, B holds:** B drones on its data pitch while the keys play A against it, so the intervals change as you play.

**Stereo spread** places A to the left and B to the right (constant-power pan), so the two worlds stay distinct instead of fusing into one tone. The saw is band-limited (PolyBLEP), so its brightness comes from real harmonics rather than aliasing.

### The first demo: Pluto : Neptune

Pluto orbits twice for every three Neptune orbits, a 2:3 resonance. The measured ratio is not exactly 3:2.

| Mode | A (Pluto) | B (Neptune) | B/A |
| --- | --- | --- | --- |
| Raw ratio | 281.0 Hz | 422.8 Hz | 1.5045, a fifth about 5.2 cents wide |
| Resonance lock | 281.0 Hz | 421.6 Hz | exactly 1.5 |
| Playable | 277.2 Hz | 207.7 Hz | a fourth: separate shifts invert the interval |

Switch from raw ratio to lock and you hear the fifth snap into tune. With saw waves, the raw fifth beats at about 2.5 Hz and the beating stops when it locks.

## Moon systems

**Voice A/B plays → Moon system** turns the chosen body's moons into the partials of one voice. Each moon's orbital frequency becomes a sine. All share one octave shift, so the slowest moon lands in 200-400 Hz and the measured ratios survive. The pitch modes apply as usual: Raw ratio keeps the measured ratios, Resonance lock snaps moons in a known chain to its ideal ratios, and Playable quantizes each partial. **Moon loudness** is Equal (a design choice, so every ratio is heard) or By size (by measured radius).

Pluto's moons make the best demo. Their periods are close to **1:3:4:5:6** (Showalter & Hamilton 2015), so their frequencies form an undertone series:

| Moon | Period | Measured, above Hydra | Resonance lock |
| --- | --- | --- | --- |
| Hydra | 38.20 d | 0 cents | base |
| Kerberos | 32.17 d | 297 cents | 6:5, a minor third (316) |
| Nix | 24.85 d | 744 cents | 3:2, a fifth (702) |
| Styx | 20.16 d | 1106 cents, nearer a major seventh | 2:1, an octave (1200) |
| Charon | 6.39 d | 3096 cents | 6:1 (3102) |

Measured, Pluto sounds like a minor chord with a major seventh. Locked, it becomes a pure minor chord with an octave and a twelfth. Other systems have their own colour: Jupiter's Galilean moons step wide, Uranus has a near-fifth (Titania above Oberon), and Neptune spans about 10 octaves (Proteus falls above hearing and is dropped, and the readout says so).

Data: periods, radii and eccentricities from JPL SSD's satellite tables. Haumea's moons from Ragozzine & Brown (2009), Dysnomia from Holler et al. (2021). Each body in `data/bodies.json` lists its sources.

## Kepler motion

**Kepler depth** lets each voice's pitch follow its body's orbital speed. A body on an eccentric orbit moves fastest at perihelion and lingers far out, so the pitch spends most of the orbit low and then swoops up briefly. The shape of that curve is real orbital mechanics: Kepler's equation plus the vis-viva equation for the body's eccentricity. **Kepler orbit time** (seconds per orbit) and the depth are design choices.

| Body | Eccentricity | Swing at full depth |
| --- | --- | --- |
| Eris | 0.438 | +/-8.1 semitones (16.3 end to end) |
| Pluto | 0.244 | +/-4.4 semitones |
| Earth | 0.017 | +/-0.3 semitones |
| Neptune | 0.010 | +/-0.2 semitones |

The preset *Kepler: Pluto swoops, Neptune steady* puts both side by side.

## Atmosphere (v0)

The atmosphere stage plays the sound as heard at a chosen distance in a chosen world's air (Earth, Mars, Titan or Pluto). It models **classical sound absorption**, which comes from viscosity and heat conduction:

```
alpha(f) = 2 pi^2 f^2 mu_eff / (rho c^3)      rho = p M / (R T)
```

Over a distance d, the loss in dB grows with f^2 and with d, and it is far larger in thin, cold air. At 10 m:

| Air | -3 dB point | Note |
| --- | --- | --- |
| Earth | above 20 kHz | classical loss is inaudible at this distance |
| Mars | about 4.4 kHz | underestimated: CO2 relaxation not modelled yet |
| Pluto | about 246 Hz | right around the tones Ecliptic plays |

**Atmosphere level** has two modes:

- **Matched to dry (A/B), the default:** each voice gets the makeup gain that restores its power, computed from the filter's known response at that voice's partials (no measuring, so no lag). Makeup is capped at +24 dB; beyond that the voice is quieter than dry, and the readout says so.
- **Physical:** applies the impedance loss relative to the same source on Earth. Pluto's air is about 90 dB quieter, so this mode floors at -80 dB.

**Not modelled yet:** molecular relaxation, which dominates absorption on Earth and Mars at audio frequencies. Also missing: Mars's two speeds of sound, and the contact path through the ground on airless worlds.

## Measured versus designed

| Mapping | Kind |
| --- | --- |
| Period to frequency, octave shift | Measured data, transparent scaling |
| Raw ratio between two bodies | Measured |
| Resonance lock (3:2) | Idealized from a known resonance |
| Quantizing (Playable) | Design choice |
| Inclination detune, up to 50 cents at 90 deg (Playable only) | Design choice: no physical basis |
| Atmosphere filter shape and -3 dB point | Measured inputs (pressure, temperature, gas), textbook formula; relaxation missing |
| Atmosphere level, Matched mode | Design choice for fair A/B listening |
| Atmosphere level, Physical mode | Impedance only, relative to Earth |
| Moon partial frequencies (Raw ratio) | Measured orbital periods, one shared octave shift |
| Moon partials under Resonance lock | Idealized from a published resonance chain |
| Moon loudness: Equal / By size | Design choice / design mapping on measured radii |
| Kepler speed curve | Real: Kepler's equation and vis-viva for the measured eccentricity |
| Kepler orbit time and depth | Design choices |

## Status

| Phase | Scope |
| --- | --- |
| 1 | Skeleton, parameters, body database, voice A ✅ |
| 2 | **v1:** voices A and B, three pitch modes, key transpose, mapping readout, presets ✅ |
| 3 | Atmosphere stage: v0 classical absorption with matched or physical level ✅; next: molecular relaxation, Mars dispersion, ground contact |
| 3b | Moon-system spectrum and Kepler motion ✅ |
| 4 | Orbit-view UI built around the mapping readout |
| 5 | Light-curve modulators and mod matrix |
| 6 | Data wavetables and granular engine (plasma-wave recordings), only if v1 earns them |
| 7 | Ship checks: CPU profiling, pluginval, licence manifest |

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Try it in FL Studio (Windows)

Every push builds a Windows VST3 in GitHub Actions. You don't need to compile anything:

1. Open the repository's **Actions** tab, pick the latest green **CI** run, and download the **Ecliptic-VST3-Windows-x64** artifact. You need to be signed in to GitHub.
2. Unzip it. Copy the `Ecliptic.vst3` folder to `C:\Program Files\Common Files\VST3`.
3. In FL Studio, open **Options > Manage plugins**, rescan, then add Ecliptic to a channel.

## Listening tests

Three presets set up the comparison. Play the same short phrase through each at roughly matched levels:

| Preset | Question |
| --- | --- |
| Test 1: Pluto : Neptune drone (raw ratio) | Does the drone hold your attention? (First listening: the 5-cent snap to the 3:2 lock is not audible as a change, so it is not the hook.) |
| Test 2: Haumea : Eris spin (playable) | Is the two-oscillator sound fun to play? |
| Test 2b: Haumea plays, Eris holds | Do changing intervals against a held world make you play on? |
| Test 3: Haumea : Eris in Pluto air (10 m) | With loudness matched, can you hear what the medium changes? Toggle **Atmosphere** on and off. |

The real test: does a patch make you play another phrase, or start recording an idea?

The smoke test also renders these comparisons, all at the same RMS level:

```bash
./build/EclipticSmokeTest_artefacts/Release/EclipticSmokeTest renders
```

## Safety and host behaviour

- `tests/StressTest.cpp` drives the processor like a hard-working DAW. It calls processBlock before prepareToPlay, re-prepares on the audio thread at 44.1-96 kHz with 32-1024 sample blocks, and sends blocks larger than announced. Meanwhile the UI thread rebuilds filters and changes presets, parameters and state. It runs in CI on Windows and in every release.
- The atmosphere filter swaps its coefficients lock-free (`Source/FirFilter.h`); the audio thread never waits or allocates.
- A final safety clip limits the output to +/-1.0. The stress test requires that it is almost never needed: under a million blocks of random concurrent changes, the peak before the clip stays below +2 dB, and fewer than 1 in 10,000 blocks touch it.

## Releases

Releases are built by GitHub Actions (`.github/workflows/release.yml`). To publish one:

```bash
git tag v0.1.0
git push origin v0.1.0
```

The pipeline builds the Windows VST3 and a standalone app, runs the unit and smoke tests, and publishes a GitHub Release. The release contains `Ecliptic-v0.1.0-Windows-x64.zip` (VST3, standalone, install notes) and `SHA256SUMS.txt`, plus notes generated from the commits since the last release.

- A tag with a suffix, such as `v0.2.0-beta.1`, is published as a **pre-release**.
- The plugin's version number comes from the tag.
- Re-running the pipeline for an existing tag replaces the release files.
- Any change to the workflow file, any pull request touching it, and manual runs do a **dry run**: everything is built, tested and packaged as a workflow artifact, and nothing is published.

Tag a commit that contains the workflow, normally on `main` after merging.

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

# Smoke test: runs the real processor and checks the rendered tones and
# atmosphere. The optional argument is a folder for the listening-test renders.
./build/EclipticSmokeTest_artefacts/Release/EclipticSmokeTest renders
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
