# Ecliptic architecture

## Principles

- **Data is the patch.** Selecting a body loads real values into oscillators, filters and modulators; the user can override everything.
- **Show where measurement ends and sound design begins.** Every data-driven parameter shows its source and scaling (for example "Haumea spin P = 3.92 h, 2^22 / P = 297.6 Hz"), and keeps that shifted data frequency separate from the final pitch after quantizing, lock, detune or transpose. Every creative mapping is labelled as one, on the control itself.
- **Prove the hook before adding engines.** v1 is two orbital oscillators. The atmosphere comes next. Wavetables and granular are added only if v1 is fun to play.
- **Playable and honest at once.** Playable mode quantizes, Raw ratio keeps the measured ratio, Resonance lock idealizes it. The readout always says which is active.

## v1 signal flow

```
  Body database (bodies.json) ──► pitch mapping (mode, shared or per-voice octave shift)
                                              │
                         keyboard transpose ──┤  (last held key, C4 = data pitch)
                                              ▼
                     Voice A ──┐
                               ├──► Mixer ──► Atmosphere (optional) ──► Output
                     Voice B ──┘
```


## Pitch mapping

`f = 1 / period`, shifted by whole octaves: `f_audio = f x 2^n`.

- **Browsing window:** 200-400 Hz. Used by Playable mode per voice, and by Raw ratio and Resonance lock for the lower voice of the pair.
- **Per-voice shifts** keep pitch classes only. **One shared shift** keeps the measured ratio. Pairs too far apart for a shared shift (for example Eris orbit with Haumea spin) are flagged as out of range in the readout.
- **Resonance lock** uses stored resonances (`resonances` in `bodies.json`), given as cycle counts a:b over the same span; f_b / f_a = b / a. Pluto:Neptune 2:3 gives Neptune = 1.5 x Pluto.

## Modules

### Orbital oscillators (A, B) — v1
Body A and B, shared period source (rotation or orbit), pitch mode, key transpose, octave offset (-4 to +4), master tune (A4 for quantizing), waveform and level per voice.
**Inclination detune** is a design mapping, not physics: up to 50 cents at 90 deg of orbital tilt (Pluto about 17 deg, Eris about 44 deg). It applies in Playable mode only, because it would corrupt a measured or locked ratio.

### Moon-system spectrum
`Source/SystemSpectrum.h`. A voice can play the chosen body's moons as sine partials. Up to 8 moons share one octave shift, with the slowest moon in the window. Raw ratio, Resonance lock (chains from `resonance_chains` in `bodies.json`) and Playable work as for the pair. Loudness is Equal or By size (radius), normalised to sum to 1. Partials above min(20 kHz, 0.45 fs), divided by the Kepler perihelion factor, are dropped. Spectrum voices get matched atmosphere gain from their whole partial set (`matchedMakeupPartials`).

### Kepler motion
`Source/Kepler.h`. Orbit phase advances uniformly (mean anomaly). Kepler's equation gives the eccentric anomaly, r/a = 1 - e cos E, and the vis-viva equation gives v / v_a = sqrt(2a/r - 1). The pitch factor is (v / v_a)^depth per voice, from that voice's body's eccentricity. It is interpolated across each chunk and clamped below 0.45 fs. The orbit time is a design time scale; the readout shows the real period and the speed-up.

### Atmosphere stage — v0
Air of (bodies with air data: Earth, Mars, Titan, Pluto), listener distance (0.5-200 m), atmosphere level (Matched to dry, or Physical), on/off.

**v0 models classical absorption only:** alpha(f) = 2 pi^2 f^2 mu_eff / (rho c^3), with rho = p M / (R T) and c measured where known, otherwise from the ideal gas law. Over distance d this is a Gaussian magnitude response exp(-k f^2), built as a linear-phase FIR (a sampled Gaussian, sigma capped at 128 samples) and run through `juce::dsp::Convolution`. The filter is rebuilt on the message thread when the air or distance changes.
- **Matched level** (default) keeps the RMS equal to the dry signal: a design choice for fair A/B listening.
- **Physical level** applies 20 log10(rho c / rho_Earth c_Earth), floored at -80 dB.
- **Not yet:** molecular relaxation (dominant on Earth and Mars, so v0 underestimates their losses), Mars dispersion (two speeds of sound), a ground-contact path for airless worlds.
- **Verified:** unit tests pin density, speed of sound, the -3 dB points and the FIR response. The smoke test measures the rendered processor against the model: at 10 m in Pluto air, voice A's 2nd harmonic drops 12.9 dB relative to its fundamental (model 12.8). Matched level holds loudness within 0.1 dB.
- **Listening test:** with source, pitch and playback level matched, can you hear what the medium changes?

### Light-curve modulators (2) — later
Measured brightness over one rotation, rate (physical x 2^n or tempo sync), depth, destination via mod matrix.

### Data wavetables and granular engine — only if v1 earns them
Single-cycle frames cut from public-domain plasma-wave recordings (Voyager, Cassini, Juno, Earth's chorus), and a grain engine over the same recordings.

## Orbit view (UI) — later
Click a body and see immediately which period drives the pitch, how it was scaled, and what that choice changes in the patch. v1 already shows this as a text readout; the orbit view draws it.

## Data pipeline

1. **Collect** constants, audio and light curves into `assets/raw/`, keeping a source URL per file.
2. **Normalize**: resample to 48 kHz, cut wavetable frames, fold light curves onto one rotation phase.
3. **Export** `bodies.json` and generated assets with a manifest of source and licence per asset.
4. **Bundle** into the plugin.

NASA media is generally not copyrighted, but the NASA logo must not be used and no endorsement may be implied. Light-curve data from papers needs a per-source licence check.
