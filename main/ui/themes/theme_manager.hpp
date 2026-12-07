#pragma once

#include "theme.hpp"

// Palette-only manager: no LVGL objects, no heap allocation, no side effects.
// Changing its palette does NOT repaint screens that were already created.
// Rebuild/restyle those widgets in the LVGL task or apply on next boot.
class ThemeManager {
public:
    ThemeManager() = default;

    const Theme &get_theme() const noexcept { return active_; }

    // Compatible with existing main.cpp: set_theme(ThemeType::AMBER).
    void set_theme(ThemeType theme) noexcept;
    void set_appearance(ThemeAppearance appearance) noexcept;
    void set_dark_mode(bool enabled) noexcept {
        set_appearance(enabled ? ThemeAppearance::DARK : ThemeAppearance::LIGHT);
    }
    void toggle_appearance() noexcept {
        set_appearance(appearance_ == ThemeAppearance::DARK
                           ? ThemeAppearance::LIGHT
                           : ThemeAppearance::DARK);
    }

    ThemeType get_theme_type() const noexcept { return type_; }
    ThemeAppearance get_appearance() const noexcept { return appearance_; }
    bool is_dark() const noexcept { return appearance_ == ThemeAppearance::DARK; }

private:
    ThemeType type_ = ThemeType::AMBER;
    ThemeAppearance appearance_ = ThemeAppearance::DARK;
    Theme active_ = CorsairThemePalette::AMBER_DARK;

    void update_palette() noexcept;
};
