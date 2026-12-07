
#include "screen_header.hpp"

#include "ui_factory.hpp"

void ScreenHeader::create(
    lv_obj_t *parent,
    const Theme &theme
)
{
    if (!parent || logo_)
        return;

    // Logo: CORSAI + R
    logo_ = UiFactory::create_label(
        parent,
        "CORSAI",
        &lv_font_montserrat_18,
        theme.accent
    );

    lv_obj_set_pos(logo_, 9, 3);

    logo_r_ = UiFactory::create_label(
        parent,
        "R",
        &lv_font_montserrat_18,
        theme.logo
    );

    lv_obj_align_to(
        logo_r_,
        logo_,
        LV_ALIGN_OUT_RIGHT_MID,
        1,
        0
    );

    // Wi-Fi status icon
    wifi_icon_ = UiFactory::create_label(
        parent,
        LV_SYMBOL_WIFI,
        &lv_font_montserrat_14,
        theme.muted
    );

    lv_obj_align(
        wifi_icon_,
        LV_ALIGN_TOP_RIGHT,
        -9,
        6
    );

    // SD card icon
    sdcard_icon_ = UiFactory::create_label(
        parent,
        LV_SYMBOL_SD_CARD,
        &lv_font_montserrat_14,
        theme.muted
    );

    lv_obj_align_to(
        sdcard_icon_,
        wifi_icon_,
        LV_ALIGN_OUT_LEFT_MID,
        -8,
        0
    );

    // Separator
    separator_ = UiFactory::create_separator(
        parent,
        9,
        HEIGHT - 2,
        302,
        theme.accent_secondary
    );

    apply_theme(theme);
}

void ScreenHeader::set_wifi_status(
    bool connected,
    const Theme &theme
)
{
    wifi_connected_ = connected;

    if (wifi_icon_)
    {
        lv_obj_set_style_text_color(
            wifi_icon_,
            lv_color_hex(
                connected ? theme.success : theme.muted
            ),
            0
        );
    }
}

void ScreenHeader::set_sd_status(
    bool mounted,
    const Theme &theme
)
{
    sd_mounted_ = mounted;

    if (sdcard_icon_)
    {
        lv_obj_set_style_text_color(
            sdcard_icon_,
            lv_color_hex(
                mounted ? theme.success : theme.muted
            ),
            0
        );
    }
}

void ScreenHeader::apply_theme(const Theme &theme)
{
    if (logo_)
    {
        lv_obj_set_style_text_color(
            logo_, lv_color_hex(theme.accent), 0
        );
    }

    if (logo_r_)
    {
        lv_obj_set_style_text_color(
            logo_r_, lv_color_hex(theme.logo), 0
        );
    }

    if (separator_)
    {
        lv_obj_set_style_bg_color(
            separator_,
            lv_color_hex(theme.accent_secondary),
            0
        );
    }

    set_wifi_status(wifi_connected_, theme);
    set_sd_status(sd_mounted_, theme);
}
