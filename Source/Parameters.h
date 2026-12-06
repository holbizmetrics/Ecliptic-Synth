#pragma once

// Parameter IDs. Keep these stable once released: hosts store automation by ID.
namespace ecliptic::param
{
    inline constexpr const char* bodyA        = "bodyA";
    inline constexpr const char* bodyB        = "bodyB";
    inline constexpr const char* periodSource = "periodSource";  // Rotation, Orbit (shared by both voices)
    inline constexpr const char* pitchMode    = "pitchMode";     // Playable, Raw ratio, Resonance lock
    inline constexpr const char* keyTranspose = "keyTranspose";  // keys transpose the pair; C4 = data pitch
    inline constexpr const char* octaveOffset = "octaveOffset";  // whole-pair octave offset, -4..+4
    inline constexpr const char* inclination  = "inclination";   // design mapping, Playable mode only
    inline constexpr const char* masterTune   = "masterTune";    // A4 reference in Hz (Playable quantizing)
    inline constexpr const char* waveformA    = "waveformA";     // Sine, Saw
    inline constexpr const char* waveformB    = "waveformB";
    inline constexpr const char* levelA       = "levelA";
    inline constexpr const char* levelB       = "levelB";
    inline constexpr const char* sourceA      = "sourceA";       // Single tone, Moon system
    inline constexpr const char* sourceB      = "sourceB";
    inline constexpr const char* moonWeights  = "moonWeights";   // Equal, By size
    inline constexpr const char* keysPlay     = "keysPlay";      // Both voices (parallel), A only (B holds)
    inline constexpr const char* stereoSpread = "stereoSpread";  // 0 = both centred, 1 = A hard left, B hard right

    inline constexpr const char* keplerDepth  = "keplerDepth";   // 0 = off, 1 = pitch follows the full speed ratio
    inline constexpr const char* keplerTime   = "keplerTime";    // seconds per orbit (design time scaling)
    inline constexpr const char* keplerTarget = "keplerTarget";  // Both voices, A only, B only

    inline constexpr const char* atmosphereOn = "atmosphereOn";  // atmosphere stage on/off
    inline constexpr const char* airOf        = "airOf";         // whose air (bodies with air data)
    inline constexpr const char* distance     = "distance";      // listener distance in metres
    inline constexpr const char* levelMode    = "levelMode";     // Matched (A/B), Physical
} // namespace ecliptic::param
