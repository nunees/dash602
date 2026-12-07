#pragma once

#include <array>
#include <cstdint>

#include "lvgl.h"
#include "page_layout.hpp"
#include "theme.hpp"

// "PAGINAS" panel opened from Settings: the dashboard style (first row,
// CLASSICO / CORRIDA), show/hide each other page, move it up or down in the
// swipe order, and choose whether to reopen the last page at power-on.
// The dashboard stays first; Settings cannot be hidden.
// Edits a copy; OK hands it back (Settings then shows SALVAR as pending).
// Full-screen, clickable without EVENT_BUBBLE. LVGL lock required.
class PagesPanel
{
public:
    using DoneCallback = void (*)(const PageLayout::Order &order, uint16_t hidden, bool resume_last,
                                  bool race_dashboard, void *context);

    void open(lv_obj_t *screen, const Theme &theme, const PageLayout::Order &order, uint16_t hidden,
              bool resume_last, bool race_dashboard, DoneCallback on_done, void *context);
    void close();
    // The page was deleted with the panel on it: drop the pointers only.
    void forget();
    bool is_open() const { return root_ != nullptr; }

private:
    // Every page except the dashboard (fixed at position 0).
    static constexpr std::size_t ROWS = PageLayout::COUNT - 1;

    struct Row
    {
        lv_obj_t *name = nullptr;
        lv_obj_t *visible = nullptr; // lv_switch
        lv_obj_t *up = nullptr;
        lv_obj_t *down = nullptr;
    };

    lv_obj_t *root_ = nullptr;
    lv_obj_t *resume_switch_ = nullptr;
    lv_obj_t *style_button_ = nullptr;
    lv_obj_t *style_label_ = nullptr;
    bool race_ = false;
    uint32_t accent_ = 0;
    uint32_t bg_ = 0;
    uint32_t surface_alt_ = 0;
    std::array<Row, ROWS> rows_ { };
    PageLayout::Order order_ { };
    uint16_t hidden_ = 0;
    DoneCallback on_done_ = nullptr;
    void *context_ = nullptr;
    uint32_t primary_ = 0;
    uint32_t muted_ = 0;

    void render();
    void move(std::size_t row, int step);

    void render_style();
    static void on_style(lv_event_t *event);
    static void on_toggle(lv_event_t *event);
    static void on_up(lv_event_t *event);
    static void on_down(lv_event_t *event);
    static void on_ok(lv_event_t *event);
    static void on_cancel(lv_event_t *event);
};
