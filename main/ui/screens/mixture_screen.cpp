#include "mixture_screen.hpp"
#include "screen_ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "debug_log.hpp"

static constexpr const char *TAG = "MIXTURE_SCREEN";

namespace {
constexpr lv_coord_t GRID_X = 36;
constexpr lv_coord_t GRID_Y = 32;
constexpr lv_coord_t CELL_W = 34;
constexpr lv_coord_t CELL_H = 21;
constexpr lv_coord_t GAP = 1;
constexpr uint32_t RESET_CONFIRM_MS = 3000;
constexpr const char *VIEW_NAMES[] = { "BLM", "O2 RICO", "TEMPO" };

void set_text(lv_obj_t *label, const char *text)
{
    const char *current = lv_label_get_text(label);
    if (!current || std::strcmp(current, text) != 0)
        lv_label_set_text(label, text);
}

lv_coord_t cell_x(std::size_t col) { return GRID_X + static_cast<lv_coord_t>(col) * (CELL_W + GAP); }
// Row 0 = lowest load, drawn at the bottom like an ECU table.
lv_coord_t cell_y(std::size_t row) { return GRID_Y + static_cast<lv_coord_t>(MixtureMap::ROWS - 1 - row) * (CELL_H + GAP); }

void format_time(float seconds, char *out, std::size_t size)
{
    if (seconds < 60.0f) std::snprintf(out, size, "%.0fs", static_cast<double>(seconds));
    else if (seconds < 3600.0f) std::snprintf(out, size, "%.0fm", static_cast<double>(seconds / 60.0f));
    else std::snprintf(out, size, "%.0fh", static_cast<double>(seconds / 3600.0f));
}

lv_obj_t *make_button(lv_obj_t *parent, const Theme &t, int x, const char *caption, lv_event_cb_t cb,
                      void *user, uintptr_t id, lv_obj_t **label_out)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_pos(b, x, 208);
    lv_obj_set_size(b, 74, 26);
    lv_obj_set_style_radius(b, 6, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(t.border), 0);
    lv_obj_set_user_data(b, reinterpret_cast<void *>(id));
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    CorsairUI::gesture(b);
    lv_obj_t *label = CorsairUI::label(b, caption, &lv_font_montserrat_12, t.primary, 0, 0);
    lv_obj_center(label);
    if (label_out) *label_out = label;
    return b;
}
} // namespace

void MixtureScreen::create()
{
    if (screen_)
        return;
    const Theme &t = theme_.get_theme();
    screen_ = CorsairUI::base(t);
    CorsairUI::header(screen_, t, "MIXTURE / BLM");

    // Row (kPa) and column (x1000 rpm) axis labels.
    for (std::size_t row = 0; row < MixtureMap::ROWS; ++row)
    {
        lv_obj_t *l = CorsairUI::label(screen_, MixtureMap::row_label(row), &lv_font_montserrat_10, t.muted,
                                       2, cell_y(row) + 5, 30);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
    }
    const lv_coord_t axis_y = cell_y(0) + CELL_H + 2;
    for (std::size_t col = 0; col < MixtureMap::COLS; ++col)
    {
        lv_obj_t *l = CorsairUI::label(screen_, MixtureMap::col_label(col), &lv_font_montserrat_10, t.muted,
                                       cell_x(col), axis_y, CELL_W);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    }
    CorsairUI::label(screen_, "kPa", &lv_font_montserrat_10, t.muted, 2, axis_y, 30);

    // Each cell is one styled label (half the objects of box + label).
    for (std::size_t i = 0; i < MixtureMap::CELLS; ++i)
    {
        lv_obj_t *c = lv_label_create(screen_);
        cells_[i] = c;
        lv_obj_set_pos(c, cell_x(i % MixtureMap::COLS), cell_y(i / MixtureMap::COLS));
        lv_obj_set_size(c, CELL_W, CELL_H);
        lv_label_set_text(c, "");
        lv_obj_set_style_text_font(c, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_align(c, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_top(c, 5, 0);
        lv_obj_set_style_radius(c, 3, 0);
        lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(c, lv_color_hex(t.surface), 0);
        lv_obj_set_style_border_color(c, lv_color_hex(t.primary), 0);
        lv_obj_set_style_border_width(c, 0, 0);
        CorsairUI::gesture(c);
    }

    info_ = CorsairUI::label(screen_, "", &lv_font_montserrat_12, t.text_secondary, 8, axis_y + 14, 304);

    for (std::size_t v = 0; v < view_buttons_.size(); ++v)
        view_buttons_[v] = make_button(screen_, t, 6 + static_cast<int>(v) * 78, VIEW_NAMES[v], on_view, this, v + 1, nullptr);
    reset_button_ = make_button(screen_, t, 240, "ZERAR", on_reset, this, 0, &reset_label_);

    style_buttons();
    render();
    DBG_LOGI(TAG, "Mixture screen created");
}

void MixtureScreen::set_reset_callback(ResetCallback callback, void *context)
{
    reset_callback_ = callback;
    reset_context_ = context;
}

void MixtureScreen::update(const MixtureMap::Grid &grid, int live_cell)
{
    if (!screen_)
        return;
    // The confirmation for ZERAR expires on its own.
    if (reset_armed_at_ && lv_tick_elaps(reset_armed_at_) > RESET_CONFIRM_MS)
    {
        reset_armed_at_ = 0;
        style_buttons();
    }
    const bool changed = !has_grid_ || live_cell != live_ ||
                         std::memcmp(&grid, &grid_, sizeof(grid)) != 0;
    if (!changed)
        return;
    grid_ = grid;
    live_ = live_cell;
    has_grid_ = true;
    // A pass over 48 labels is cheap; LVGL skips unchanged style values.
    render();
}

void MixtureScreen::render()
{
    for (std::size_t i = 0; i < MixtureMap::CELLS; ++i)
        render_cell(i);
    render_info();
}

void MixtureScreen::render_cell(std::size_t i)
{
    const Theme &t = theme_.get_theme();
    lv_obj_t *c = cells_[i];
    const MixtureMap::Cell &cell = grid_[i];

    char text[12] = ""; // fits any int or time string
    uint32_t bg = t.surface;
    uint32_t fg = t.text_secondary;
    lv_opa_t opa = LV_OPA_COVER;

    if (cell.enough())
    {
        fg = t.bg;
        switch (view_)
        {
            case View::BLM:
            {
                // + = ECU adding fuel (engine lean), - = removing (rich).
                const int d = static_cast<int>(std::lround(cell.blm())) - 128;
                std::snprintf(text, sizeof(text), "%+d", d);
                const int a = std::abs(d);
                bg = a <= 3 ? t.success : d > 0 ? (a <= 8 ? t.warning : t.error) : (a <= 8 ? t.info : t.cold);
                break;
            }
            case View::RICH:
            {
                const float r = cell.rich_percent();
                std::snprintf(text, sizeof(text), "%.0f", static_cast<double>(r));
                bg = (r >= 35.0f && r <= 65.0f) ? t.success
                   : r < 35.0f ? (r < 20.0f ? t.error : t.warning)
                               : (r > 80.0f ? t.cold : t.info);
                break;
            }
            case View::TIME:
            {
                float max_s = 0.0f;
                for (const auto &other : grid_) max_s = std::max(max_s, other.seconds);
                format_time(cell.seconds, text, sizeof(text));
                bg = t.accent;
                // Brighter where more time was spent (log scale reads better).
                const float k = max_s > 0.0f ? std::log1p(cell.seconds) / std::log1p(max_s) : 0.0f;
                constexpr float LO = static_cast<float>(LV_OPA_20), HI = static_cast<float>(LV_OPA_COVER);
                opa = static_cast<lv_opa_t>(LO + k * (HI - LO));
                fg = k > 0.5f ? t.bg : t.primary;
                break;
            }
            default:
                break;
        }
    }
    set_text(c, text);
    lv_obj_set_style_bg_color(c, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(c, opa, 0);
    lv_obj_set_style_text_color(c, lv_color_hex(fg), 0);
    lv_obj_set_style_border_width(c, static_cast<int>(i) == live_ ? 2 : 0, 0);
}

void MixtureScreen::render_info()
{
    if (live_ < 0 || live_ >= static_cast<int>(MixtureMap::CELLS))
    {
        set_text(info_, "Celula atual: motor parado ou sem dados");
        return;
    }
    const std::size_t i = static_cast<std::size_t>(live_);
    const MixtureMap::Cell &cell = grid_[i];
    char time[12];
    format_time(cell.seconds, time, sizeof(time));
    char text[96];
    if (cell.enough())
        std::snprintf(text, sizeof(text), "%s rpm / %s kPa   BLM %.0f (%+.0f)   rico %.0f%%   %s",
                      MixtureMap::col_label(i % MixtureMap::COLS), MixtureMap::row_label(i / MixtureMap::COLS),
                      static_cast<double>(cell.blm()), static_cast<double>(cell.blm() - 128.0f),
                      static_cast<double>(cell.rich_percent()), time);
    else
        std::snprintf(text, sizeof(text), "%s rpm / %s kPa   coletando... %s (motor > %.0f\xC2\xB0" "C)",
                      MixtureMap::col_label(i % MixtureMap::COLS), MixtureMap::row_label(i / MixtureMap::COLS),
                      time, static_cast<double>(MixtureMap::MIN_COOLANT_C));
    set_text(info_, text);
}

void MixtureScreen::style_buttons()
{
    const Theme &t = theme_.get_theme();
    for (std::size_t v = 0; v < view_buttons_.size(); ++v)
    {
        const bool on = static_cast<std::size_t>(view_) == v;
        lv_obj_set_style_bg_color(view_buttons_[v], lv_color_hex(on ? t.accent : t.surface_alt), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(view_buttons_[v], 0), lv_color_hex(on ? t.bg : t.primary), 0);
    }
    const bool armed = reset_armed_at_ != 0;
    lv_obj_set_style_bg_color(reset_button_, lv_color_hex(armed ? t.error : t.surface_alt), 0);
    lv_obj_set_style_text_color(reset_label_, lv_color_hex(armed ? t.bg : t.primary), 0);
    set_text(reset_label_, armed ? "CONFIRMA?" : "ZERAR");
}

void MixtureScreen::on_view(lv_event_t *event)
{
    auto *self = static_cast<MixtureScreen *>(lv_event_get_user_data(event));
    auto *button = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    if (!self || !button) return;
    const uintptr_t id = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(button));
    if (id < 1 || id > static_cast<uintptr_t>(View::COUNT)) return;
    self->view_ = static_cast<View>(id - 1);
    self->style_buttons();
    self->render();
}

void MixtureScreen::on_reset(lv_event_t *event)
{
    auto *self = static_cast<MixtureScreen *>(lv_event_get_user_data(event));
    if (!self) return;
    // Two taps within 3 s: the map holds hours of driving.
    if (self->reset_armed_at_ == 0)
    {
        self->reset_armed_at_ = lv_tick_get();
        if (self->reset_armed_at_ == 0) self->reset_armed_at_ = 1;
    }
    else
    {
        self->reset_armed_at_ = 0;
        if (self->reset_callback_) self->reset_callback_(self->reset_context_);
        self->grid_ = MixtureMap::Grid { };
        self->render();
    }
    self->style_buttons();
}

void MixtureScreen::destroy()
{
    if (!screen_)
        return;
    lv_obj_delete_async(screen_);
    screen_ = reset_button_ = reset_label_ = info_ = nullptr;
    cells_ = { };
    view_buttons_ = { };
    has_grid_ = false;
    reset_armed_at_ = 0;
}
