#pragma once

// Parameter IDs. Keep these stable once released: hosts store automation by ID.
namespace ecliptic::param
{
    inline constexpr const char* bodyA         = "bodyA";
    inline constexpr const char* periodSourceA = "periodSourceA";  // Rotation, Orbit
    inline constexpr const char* autoOctave    = "autoOctave";
    inline constexpr const char* octaveShiftA  = "octaveShiftA";   // used when autoOctave is off
    inline constexpr const char* quantize      = "quantize";       // Off, Chromatic
    inline constexpr const char* waveformA     = "waveformA";      // Sine, Saw
    inline constexpr const char* inclination   = "inclination";    // inclination detune on/off
    inline constexpr const char* masterTune    = "masterTune";     // A4 reference in Hz
    inline constexpr const char* levelA        = "levelA";
} // namespace ecliptic::param
