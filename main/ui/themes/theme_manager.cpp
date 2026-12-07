#include "theme_manager.hpp"

void ThemeManager::set_theme(ThemeType theme) noexcept
{
    // MODERN aliases COLORFUL; anything past COUNT is ignored.
    if (static_cast<uint8_t>(theme) >= static_cast<uint8_t>(ThemeType::COUNT))
        return;

    type_ = theme;
    update_palette();
}

void ThemeManager::set_appearance(ThemeAppearance appearance) noexcept
{
    if (appearance != ThemeAppearance::DARK &&
        appearance != ThemeAppearance::LIGHT)
        return;

    appearance_ = appearance;
    update_palette();
}

void ThemeManager::update_palette() noexcept
{
    const auto &entry = CorsairThemePalette::PALETTES[static_cast<uint8_t>(type_)];
    active_ = appearance_ == ThemeAppearance::LIGHT ? *entry.light : *entry.dark;
}
