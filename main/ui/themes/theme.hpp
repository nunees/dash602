#pragma once

#include <cstdint>

// Existing selection remains compatible with ThemeType::AMBER / COLORFUL.
// MODERN is a descriptive alias for COLORFUL, not a third theme ID.
enum class ThemeType : uint8_t {
    AMBER = 0,
    COLORFUL = 1,
    MODERN = COLORFUL,
    SPORT = 2,     // carbon black + racing red
    ELECTRIC = 3,  // graphite + electric mint (EV style)
    AURORA = 4,    // deep indigo + violet/magenta neon
    COUNT = 5,
};

enum class ThemeAppearance : uint8_t {
    DARK = 0,
    LIGHT = 1,
};

// 0xRRGGBB, suitable for lv_color_hex(theme.field).
// Keep legacy field names: all existing Dashboard/Fuel/DTC/etc. call sites
// can continue reading theme_.get_theme().<field>.
struct Theme {
    uint32_t bg;               // Main screen background
    uint32_t surface;          // Card/panel background
    uint32_t surface_alt;      // Card border/raised surface
    uint32_t primary;          // Primary figures and text
    uint32_t text_secondary;   // Labels and secondary text
    uint32_t muted;            // Unavailable / disabled values
    uint32_t accent;           // Brand highlight
    uint32_t accent_secondary; // Secondary accent and charts
    uint32_t logo;             // Corsair logomark highlight
    uint32_t success;          // Connected, healthy, OK
    uint32_t warning;          // Caution / check needed (legacy name)
    uint32_t error;            // Failure / critical alert (legacy name)
    uint32_t cold;             // Cold engine / low temperature
    uint32_t hot;              // Hot engine / high temperature
    uint32_t attention;        // Yellow caution (semantic color)
    uint32_t info;             // Informational state
    uint32_t border;           // Neutral border
    uint32_t text;             // Neutral readable text
    uint32_t disabled;         // Disabled controls
};

namespace CorsairThemePalette {

// -------- AMBER CLASSIC: dark instrument cluster --------
inline constexpr Theme AMBER_DARK = {
    0x080908, // bg
    0x141411, // surface
    0x2A281F, // surface_alt
    0xFFC16A, // primary
    0xDBBD8F, // text_secondary
    0x99866C, // muted
    0xFFA31A, // accent
    0xD78316, // accent_secondary
    0xFFD27A, // logo
    0x42D58B, // success (green)
    0xF5CA41, // warning (yellow)
    0xFF6666, // error (red)
    0x59B4FF, // cold (blue)
    0xFF5A45, // hot (red-orange)
    0xFFD34D, // attention (yellow)
    0x69B9FF, // info (blue)
    0x40372C, // border
    0xF5E4C7, // text
    0x756B5D  // disabled
};

// -------- AMBER CLASSIC: light vintage ivory --------
inline constexpr Theme AMBER_LIGHT = {
    0xF7F1E7,
    0xFFFCF6,
    0xE8DAC4,
    0x663B08,
    0x685037,
    0x807361,
    0xA35A00,
    0xBD781D,
    0x8A4D04,
    0x17794F,
    0x9A6700,
    0xB8232C,
    0x146CC0,
    0xC32D25,
    0x966200,
    0x195D9D,
    0xD4C4A9,
    0x30271C,
    0x9B9488
};

// -------- MODERN DASHBOARD: dark navy/cyan --------
inline constexpr Theme MODERN_DARK = {
    0x080F1C,
    0x142237,
    0x273A51,
    0xF2F7FF,
    0xA8BED5,
    0x8496AC,
    0x39C5F6,
    0x9294FF,
    0x65E4C5,
    0x4ADE80,
    0xFACC4B,
    0xFB6877,
    0x63A9FF,
    0xFF6659,
    0xFFD24D,
    0x60CCFF,
    0x31435A,
    0xF2F7FF,
    0x70849C
};

// -------- MODERN DASHBOARD: light clean slate --------
inline constexpr Theme MODERN_LIGHT = {
    0xF0F5FA,
    0xFFFFFF,
    0xDCE8F3,
    0x162D42,
    0x4B647D,
    0x73869A,
    0x0868AE,
    0x6358BF,
    0x087F80,
    0x18754A,
    0x946000,
    0xB93449,
    0x126AC5,
    0xC32A2F,
    0x9F6400,
    0x145F9F,
    0xC8D8E7,
    0x152C40,
    0x9AA9B7
};

// -------- SPORT RED: carbon black, racing red --------
inline constexpr Theme SPORT_DARK = {
    0x0A0A0B, // bg
    0x161618, // surface
    0x2A2A2E, // surface_alt
    0xF4F4F5, // primary
    0xB4B4BB, // text_secondary
    0x7A7A82, // muted
    0xFF2D3D, // accent
    0xFF7A45, // accent_secondary
    0xFF4D5B, // logo
    0x3DDC84, // success
    0xFFC53D, // warning
    0xFF3B30, // error
    0x4DA3FF, // cold
    0xFF453A, // hot
    0xFFD60A, // attention
    0x64D2FF, // info
    0x3A3A40, // border
    0xF4F4F5, // text
    0x5C5C63  // disabled
};

inline constexpr Theme SPORT_LIGHT = {
    0xF4F4F6, 0xFFFFFF, 0xE2E2E7, 0x18181B, 0x52525B, 0x8A8A93,
    0xD7192A, 0xE5532A, 0xC41424, 0x16803C, 0xA16207, 0xC81E1E,
    0x1D6FD1, 0xC2261C, 0xA16207, 0x0E7490, 0xD4D4DA, 0x18181B, 0xA1A1AA
};

// -------- ELECTRIC: graphite, electric mint (EV style) --------
inline constexpr Theme ELECTRIC_DARK = {
    0x0B0F0E, // bg
    0x141B1A, // surface
    0x22302D, // surface_alt
    0xE8FFF8, // primary
    0x9FC2B8, // text_secondary
    0x6E8A83, // muted
    0x00E5A8, // accent
    0x2DD4BF, // accent_secondary
    0x7CFFD4, // logo
    0x34D399, // success
    0xFBBF24, // warning
    0xF87171, // error
    0x38BDF8, // cold
    0xFB7185, // hot
    0xFDE047, // attention
    0x22D3EE, // info
    0x2B3B37, // border
    0xE8FFF8, // text
    0x51645F  // disabled
};

inline constexpr Theme ELECTRIC_LIGHT = {
    0xEEF6F3, 0xFFFFFF, 0xD5E8E1, 0x0F2A24, 0x3F5F57, 0x6E8A83,
    0x00936B, 0x0F8A80, 0x007A59, 0x15803D, 0x9A6700, 0xB91C1C,
    0x0369A1, 0xBE123C, 0x9A6700, 0x0E7490, 0xC3DAD2, 0x0F2A24, 0x97ADA6
};

// -------- AURORA: deep indigo, violet/magenta neon --------
inline constexpr Theme AURORA_DARK = {
    0x0D0B1A, // bg
    0x18152B, // surface
    0x2B2645, // surface_alt
    0xF3EEFF, // primary
    0xB9AEE0, // text_secondary
    0x8279A8, // muted
    0xB36BFF, // accent
    0xFF5FD2, // accent_secondary
    0x7DD3FC, // logo
    0x4ADE80, // success
    0xFACC15, // warning
    0xFF5C7A, // error
    0x60A5FA, // cold
    0xFF6B6B, // hot
    0xFDE047, // attention
    0x7DD3FC, // info
    0x342E55, // border
    0xF3EEFF, // text
    0x5E5785  // disabled
};

inline constexpr Theme AURORA_LIGHT = {
    0xF4F1FB, 0xFFFFFF, 0xE4DDF5, 0x24184A, 0x5B4E86, 0x8A80AA,
    0x7C3AED, 0xC026D3, 0x0369A1, 0x15803D, 0x9A6700, 0xBE123C,
    0x1D4ED8, 0xB91C1C, 0x9A6700, 0x0369A1, 0xD6CDEE, 0x24184A, 0xA59DC2
};

struct PaletteEntry {
    const char *name; // shown in Settings
    const Theme *dark;
    const Theme *light;
};

// Indexed by ThemeType. Keep in the same order as the enum.
inline constexpr PaletteEntry PALETTES[] = {
    {"AMBER CLASSIC", &AMBER_DARK, &AMBER_LIGHT},
    {"MODERN DASH", &MODERN_DARK, &MODERN_LIGHT},
    {"SPORT RED", &SPORT_DARK, &SPORT_LIGHT},
    {"ELECTRIC", &ELECTRIC_DARK, &ELECTRIC_LIGHT},
    {"AURORA", &AURORA_DARK, &AURORA_LIGHT},
};
static_assert(sizeof(PALETTES) / sizeof(PALETTES[0]) == static_cast<unsigned>(ThemeType::COUNT),
              "PALETTES must have one entry per ThemeType");

} // namespace CorsairThemePalette
