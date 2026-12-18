#pragma once

// Shared constants for the Liberty plugin family.
// Framework-free: this header uses only the C++ standard library.

namespace liberty
{
    constexpr const char* kFamilyName = "Liberty";

    // Theme colours as 0xAARRGGBB. Accents are sampled from the Liberty Music Ray
    // logo and brightened for a dark background. Starting values, tuned by eye.
    namespace theme
    {
        // Surfaces
        constexpr unsigned int background = 0xFF0C0A12;
        constexpr unsigned int panel      = 0xFF15121B;
        constexpr unsigned int edge       = 0xFF2B2237;
        constexpr unsigned int track      = 0xFF2C2638;
        constexpr unsigned int body       = 0xFF0F0C14;
        constexpr unsigned int text       = 0xFFDEDAE6;
        constexpr unsigned int mutedText  = 0xFF7B7488;

        // Accents
        constexpr unsigned int neonCyan    = 0xFF19F0FF; // lead colour, knob arcs
        constexpr unsigned int neonGreen   = 0xFF39FF6A; // active and touched states
        constexpr unsigned int neonMagenta = 0xFFE81FC0;
        constexpr unsigned int neonViolet  = 0xFF8C6BFF;
        constexpr unsigned int neonOrange  = 0xFFFF5A2E; // wordmark
        constexpr unsigned int neonYellow  = 0xFFFFEA1A; // small highlights
    }

    // Host limit found by testing in Live 12: more than this many automatable
    // parameters in one plugin corrupts the automation of every lane.
    constexpr int kMaxAutomatable = 128;

    // Returns the library version string, so plugins can show it in an About box.
    const char* sharedVersion();
}
