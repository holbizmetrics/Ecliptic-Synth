# Ecliptic architecture

## Principles

- **Data is the patch.** Selecting a body loads real values into oscillators, filters and modulators; the user can override everything.
- **Honest by design.** Every data-driven parameter can show its source and scaling (for example "Haumea spin × 2^22").
- **Three layers of realism:** real recordings as samples, real numbers as mappings, creative synthesis on top.
- **Playable first.** Pitches quantize to a scale by default; "raw ratio" mode keeps pure data tuning.

## Signal flow

```
                 ┌──────────── Body database (bodies.json) ────────────┐
                 │ real values                                         │
                 ▼                                                     ▼
  Orbital oscillators A/B ─┐
  Data wavetables ─────────┼──► Mixer ──► Atmosphere stage ──► Output
  Granular engine ─────────┘
                 ▲                                                     ▲
                 └───── Light-curve modulators + mod matrix ───────────┘
```

## Modules

### Orbital oscillators (A, B)
Body, period source (rotation / orbit / moon orbit), octave shift (auto or 0–60), quantize, ratio lock B:A from real resonances, waveform, level, pan.
**Inclination** (0–90°, default = the body's real orbital tilt, Pluto ≈ 17°, Eris ≈ 44°) detunes and widens the further a world orbits from the ecliptic.

### Data wavetables
Single-cycle frames (2048 samples) cut from public-domain plasma-wave recordings (Voyager, Cassini, Juno, Earth's chorus). Frame position, morph, smoothing, freeze.

### Granular engine
Source, position and spray, grain size 5–500 ms, density 1–200 grains/s, pitch spread, reverse chance.

### Atmosphere stage
Medium (air / thin air / ground / gas giant / vacuum), surface pressure (log, 0–92 bar), gas mix (sets absorption and speed of sound), listener distance (more high-frequency loss and delay), Mars dispersion (lows travel slower than highs), wind. Airless bodies switch to a contact (ground) resonator.

### Light-curve modulators (2)
Measured brightness over one rotation, rate (physical × 2^n or tempo sync), depth, destination via mod matrix.

## Data pipeline

1. **Collect** constants, audio and light curves into `assets/raw/`, keeping a source URL per file.
2. **Normalize**: resample to 48 kHz, cut wavetable frames, fold light curves onto one rotation phase.
3. **Export** `bodies.json` and generated assets with a manifest of source and licence per asset.
4. **Bundle** into the plugin.

NASA media is generally not copyrighted, but the NASA logo must not be used and no endorsement may be implied. Light-curve data from papers needs a per-source licence check.
