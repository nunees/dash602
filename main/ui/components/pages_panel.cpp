#include "pages_panel.hpp"

#include <utility>

#include "ui_factory.hpp"

namespace {
constexpr lv_coord_t ROW_H = 30;

lv_obj_t *make_button(lv_obj_t *parent, const Theme &t, int x, int y, int w, int h, const char *caption,
                      lv_event_cb_t cb, void *user, uint32_t bg, uint32_t fg)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, w, h);
    lv_obj_set_style_bg_color(button, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(t.accent_secondary), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(button, LV_OPA_40, LV_STATE_DISABLED);
    lv_obj_set_style_radius(button, 6, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_border_width(button, 0, 0);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, user);
    lv_obj_t *label = UiFactory::create_label(button, caption, &lv_font_montserrat_12, fg);
    lv_obj_center(label);
    return button;
}

lv_obj_t *make_switch(lv_obj_t *parent, const Theme &t, int x, int y)
{
    lv_obj_t *sw = lv_switch_create(parent);
    lv_obj_set_pos(sw, x, y);
    lv_obj_set_size(sw, 44, 22);
    lv_obj_set_style_bg_color(sw, lv_color_hex(t.surface_alt), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, lv_color_hex(t.accent), static_cast<lv_style_selector_t>(LV_PART_INDICATOR) | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, lv_color_hex(t.primary), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(sw, LV_OPA_50, static_cast<lv_style_selector_t>(LV_PART_INDICATOR) | LV_STATE_DISABLED);
    return sw;
}

void set_enabled(lv_obj_t *obj, bool enabled)
{
    if (enabled) lv_obj_remove_state(obj, LV_STATE_DISABLED);
    else lv_obj_add_state(obj, LV_STATE_DISABLED);
}
} // namespace

void PagesPanel::open(lv_obj_t *screen, const Theme &t, const PageLayout::Order &order, uint16_t hidden,
                      bool resume_last, bool race_dashboard, DoneCallback on_done, void *context)
{
    if (!screen || root_)
        return;
    order_ = PageLayout::valid_order(order) ? order : PageLayout::DEFAULT_ORDER;
    hidden_ = hidden;
    on_done_ = on_done;
    context_ = context;
    primary_ = t.primary;
    muted_ = t.muted;
    accent_ = t.accent;
    bg_ = t.bg;
    surface_alt_ = t.surface_alt;
    race_ = race_dashboard;

    root_ = lv_obj_create(screen);
    lv_obj_remove_style_all(root_);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_size(root_, 320, 240);
    lv_obj_set_style_bg_color(root_, lv_color_hex(t.bg), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *title = UiFactory::create_label(root_, "PAGINAS", &lv_font_montserrat_14, t.accent);
    lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -10, 7); // top-left: HeaderStatus icons
    lv_obj_t *columns = UiFactory::create_label(root_, "VISIVEL   ORDEM", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_set_pos(columns, 160, 30);

    // Scrollable list: 12 rows do not fit on 240 px.
    lv_obj_t *list = lv_obj_create(root_);
    lv_obj_remove_style_all(list);
    lv_obj_set_pos(list, 0, 44);
    lv_obj_set_size(list, 320, 152);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(list, lv_color_hex(t.accent), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(list, LV_OPA_60, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);

    // Row 0: the dashboard, always first; choose its style here.
    lv_obj_t *dash = UiFactory::create_label(list, PageLayout::title(PageLayout::id(ScreenID::DASHBOARD)),
                                             &lv_font_montserrat_12, t.primary);
    lv_obj_set_pos(dash, 12, 8);
    style_button_ = make_button(list, t, 160, 3, 148, 24, "", on_style, this, t.surface_alt, t.primary);
    style_label_ = lv_obj_get_child(style_button_, 0);

    for (std::size_t i = 0; i < ROWS; ++i)
    {
        Row &row = rows_[i];
        const auto y = static_cast<int>(i + 1) * ROW_H;
        void *user = reinterpret_cast<void *>(i);
        row.name = UiFactory::create_label(list, "", &lv_font_montserrat_12, t.primary);
        lv_obj_set_pos(row.name, 12, y + 8);
        lv_obj_set_width(row.name, 140);
        row.visible = make_switch(list, t, 160, y + 4);
        lv_obj_set_user_data(row.visible, user);
        lv_obj_add_event_cb(row.visible, on_toggle, LV_EVENT_VALUE_CHANGED, this);
        row.up = make_button(list, t, 214, y + 3, 44, 24, LV_SYMBOL_UP, on_up, this, t.surface_alt, t.primary);
        lv_obj_set_user_data(row.up, user);
        row.down = make_button(list, t, 264, y + 3, 44, 24, LV_SYMBOL_DOWN, on_down, this, t.surface_alt, t.primary);
        lv_obj_set_user_data(row.down, user);
    }

    lv_obj_t *note = UiFactory::create_label(root_, "ULTIMA PAGINA\nAO LIGAR", &lv_font_montserrat_10, t.text_secondary);
    lv_obj_set_pos(note, 10, 204);
    resume_switch_ = make_switch(root_, t, 100, 208);
    if (resume_last) lv_obj_add_state(resume_switch_, LV_STATE_CHECKED);
    make_button(root_, t, 156, 202, 76, 32, "CANCELAR", on_cancel, this, t.surface_alt, t.primary);
    make_button(root_, t, 240, 202, 72, 32, "OK", on_ok, this, t.accent, t.bg);

    render();
    render_style();
}

void PagesPanel::render_style()
{
    if (!style_button_)
        return;
    lv_label_set_text(style_label_, race_ ? "ESTILO: CORRIDA" : "ESTILO: CLASSICO");
    lv_obj_set_style_bg_color(style_button_, lv_color_hex(race_ ? accent_ : surface_alt_), 0);
    lv_obj_set_style_text_color(style_label_, lv_color_hex(race_ ? bg_ : primary_), 0);
}

void PagesPanel::on_style(lv_event_t *event)
{
    auto *self = static_cast<PagesPanel *>(lv_event_get_user_data(event));
    if (!self || !self->root_)
        return;
    self->race_ = !self->race_;
    self->render_style();
}

void PagesPanel::close()
{
    if (root_)
        lv_obj_delete(root_);
    forget();
}

void PagesPanel::forget()
{
    root_ = resume_switch_ = style_button_ = style_label_ = nullptr;
    rows_ = { };
    on_done_ = nullptr;
    context_ = nullptr;
}

void PagesPanel::render()
{
    for (std::size_t i = 0; i < ROWS; ++i)
    {
        const Row &row = rows_[i];
        const uint8_t page = order_[i + 1];
        const bool locked = (PageLayout::ALWAYS_VISIBLE & (1U << page)) != 0;
        const bool shown = locked || !(hidden_ & (1U << page));
        lv_label_set_text(row.name, PageLayout::title(page));
        lv_obj_set_style_text_color(row.name, lv_color_hex(shown ? primary_ : muted_), 0);
        if (shown) lv_obj_add_state(row.visible, LV_STATE_CHECKED);
        else lv_obj_remove_state(row.visible, LV_STATE_CHECKED);
        set_enabled(row.visible, !locked);
        set_enabled(row.up, i > 0);
        set_enabled(row.down, i + 1 < ROWS);
    }
}

void PagesPanel::move(std::size_t row, int step)
{
    const std::size_t a = row + 1; // order_ index (0 = dashboard)
    const std::size_t b = step < 0 ? a - 1 : a + 1;
    if (b < 1 || b >= PageLayout::COUNT)
        return;
    std::swap(order_[a], order_[b]);
    render();
}

void PagesPanel::on_toggle(lv_event_t *event)
{
    auto *self = static_cast<PagesPanel *>(lv_event_get_user_data(event));
    auto *sw = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    if (!self || !self->root_ || !sw)
        return;
    const auto row = reinterpret_cast<std::size_t>(lv_obj_get_user_data(sw));
    if (row >= ROWS)
        return;
    const uint8_t page = self->order_[row + 1];
    const auto bit = static_cast<uint16_t>(1U << page);
    if (lv_obj_has_state(sw, LV_STATE_CHECKED)) self->hidden_ = static_cast<uint16_t>(self->hidden_ & ~bit);
    else self->hidden_ = static_cast<uint16_t>(self->hidden_ | bit);
    self->hidden_ = static_cast<uint16_t>(self->hidden_ & ~PageLayout::ALWAYS_VISIBLE);
    self->render();
}

void PagesPanel::on_up(lv_event_t *event)
{
    auto *self = static_cast<PagesPanel *>(lv_event_get_user_data(event));
    auto *button = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    if (self && self->root_ && button)
        self->move(reinterpret_cast<std::size_t>(lv_obj_get_user_data(button)), -1);
}

void PagesPanel::on_down(lv_event_t *event)
{
    auto *self = static_cast<PagesPanel *>(lv_event_get_user_data(event));
    auto *button = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    if (self && self->root_ && button)
        self->move(reinterpret_cast<std::size_t>(lv_obj_get_user_data(button)), 1);
}

void PagesPanel::on_ok(lv_event_t *event)
{
    auto *self = static_cast<PagesPanel *>(lv_event_get_user_data(event));
    if (!self || !self->root_)
        return;
    const bool resume = lv_obj_has_state(self->resume_switch_, LV_STATE_CHECKED);
    const DoneCallback done = self->on_done_;
    void *context = self->context_;
    const PageLayout::Order order = self->order_;
    const uint16_t hidden = self->hidden_;
    const bool race = self->race_;
    self->close();
    if (done)
        done(order, hidden, resume, race, context);
}

void PagesPanel::on_cancel(lv_event_t *event)
{
    auto *self = static_cast<PagesPanel *>(lv_event_get_user_data(event));
    if (self)
        self->close();
}
