// SPDX-License-Identifier: GPL-3.0-or-later
#include "notes/note_window.h"
#include "audio/audio.h"
#include "core/look.h"
#include "notes/voice_view.h"
#include <algorithm>
#include <glib/gstdio.h>

namespace {

std::string when_text(int64_t epoch, bool shortform = false) {
    return Glib::DateTime::create_now_local(static_cast<gint64>(epoch)).format(shortform ? "%a %m-%d %H:%M" : "%a %Y-%m-%d %H:%M");
}

Gtk::MenuItem *item(Gtk::Menu &menu, const std::string &label, std::function<void()> act, bool mnemonic = true) {
    auto *m = Gtk::manage(new Gtk::MenuItem(label, mnemonic));
    m->signal_activate().connect([act] { act(); });
    menu.append(*m);
    return m;
}

void check(Gtk::Menu &menu, const std::string &label, bool on, std::function<void(bool)> act) {
    auto *m = Gtk::manage(new Gtk::CheckMenuItem(label, true));
    m->set_active(on);
    m->signal_toggled().connect([m, act] { act(m->get_active()); });
    menu.append(*m);
}

void separator(Gtk::Menu &menu) { menu.append(*Gtk::manage(new Gtk::SeparatorMenuItem())); }

}  // namespace

NoteWindow::NoteWindow(App &app, int64_t group_id) : app_(app), group_(app.store.group(group_id)) {
    set_decorated(false);
    set_size_request(200, -1);
    get_style_context()->add_class("lcos-note");
    add_events(Gdk::BUTTON_PRESS_MASK);

    auto button = [this](const char *text, const char *tip, std::function<void()> act) {
        auto *b = Gtk::manage(new Gtk::Button(text));
        b->set_tooltip_text(tip);
        b->set_focus_on_click(false);
        b->get_style_context()->add_class("winbtn");
        b->signal_clicked().connect([act] { act(); });
        return b;
    };
    bar_.get_style_context()->add_class("titlebar-lcos");
    title_.set_ellipsize(Pango::ELLIPSIZE_END);
    title_.set_xalign(0);
    bar_.pack_start(*button("≡", "Note menu", [this] { show_menu(nullptr); }), Gtk::PACK_SHRINK);
    bar_.pack_start(title_, Gtk::PACK_EXPAND_WIDGET, 6);
    bar_.pack_end(*button("✕", "Hide note (Esc)", [this] { hide_note(); }), Gtk::PACK_SHRINK);
    bar_.pack_end(*button("□", "Maximize", [this] {
        if (get_window() && (get_window()->get_state() & Gdk::WINDOW_STATE_MAXIMIZED)) unmaximize();
        else maximize();
    }), Gtk::PACK_SHRINK);
    bar_.pack_end(*button("_", "Minimize", [this] { iconify(); }), Gtk::PACK_SHRINK);
    bar_.pack_end(*button("+", "New tab (Ctrl+T)", [this] { new_tab(); }), Gtk::PACK_SHRINK);
    bar_.pack_end(*button("\u266a", "Voice note on / off (Alt+T or Ctrl+Shift+V)", [this] { toggle_voice(); }),
                  Gtk::PACK_SHRINK);
    bar_events_.add(bar_);
    bar_events_.signal_button_press_event().connect([this](GdkEventButton *e) {
        if (e->button == 3) show_menu(reinterpret_cast<GdkEvent *>(e));
        else if (e->button == 1 && e->type == GDK_2BUTTON_PRESS) set_rolled(!group_.rolled);
        else if (e->button == 1 && e->type == GDK_BUTTON_PRESS)
            begin_move_drag(e->button, int(e->x_root), int(e->y_root), e->time);
        return true;
    });

    tabs_.set_scrollable(true);
    tabs_.set_show_border(false);
    switch_ = tabs_.signal_switch_page().connect([this](Gtk::Widget *, guint) { update_footer(); });

    modified_.set_xalign(0);
    modified_.set_ellipsize(Pango::ELLIPSIZE_END);
    foot_.get_style_context()->add_class("foot");
    body_.get_style_context()->add_class("bodyarea");
    foot_.pack_start(modified_, Gtk::PACK_EXPAND_WIDGET, 4);
    auto *grip = Gtk::manage(new Gtk::EventBox());
    grip->add(*Gtk::manage(new Gtk::Label("◢")));
    grip->add_events(Gdk::BUTTON_PRESS_MASK);
    grip->signal_button_press_event().connect([this](GdkEventButton *e) {
        begin_resize_drag(Gdk::WINDOW_EDGE_SOUTH_EAST, e->button, int(e->x_root), int(e->y_root), e->time);
        return true;
    });
    foot_.pack_end(*grip, Gtk::PACK_SHRINK, 2);

    body_.pack_start(tabs_);
    body_.pack_start(foot_, Gtk::PACK_SHRINK);
    outer_.set_border_width(4);           // this margin is the resize border
    outer_.pack_start(bar_events_, Gtk::PACK_SHRINK);
    outer_.pack_start(body_);
    add(outer_);
    outer_.show_all();

    css_ = Gtk::CssProvider::create();
    Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), css_,
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    reload();
    apply_look();
    ready_ = true;
}

NoteWindow::~NoteWindow() {
    autosave_.disconnect();
    flicker_tick_.disconnect();
    geometry_save_.disconnect();
    switch_.disconnect();
    while (tabs_.get_n_pages()) tabs_.remove_page(0);   // detach before the pages are freed
    if (css_) Gtk::StyleContext::remove_provider_for_screen(Gdk::Screen::get_default(), css_);
}

void NoteWindow::reload() {
    flush();
    int keep = tabs_.get_current_page();
    switch_.block();                      // page indexes do not match pages_ while rebuilding
    while (tabs_.get_n_pages()) tabs_.remove_page(0);
    pages_.clear();
    for (const Note &n : app_.store.notes(group_.id)) add_page(n);
    if (keep >= 0 && keep < tabs_.get_n_pages()) tabs_.set_current_page(keep);
    tabs_.set_show_tabs(pages_.size() > 1);
    switch_.unblock();
    update_footer();
}

void NoteWindow::add_page(const Note &n) {
    auto tab = std::make_unique<Tab>();
    Tab *t = tab.get();
    t->id = n.id;
    t->title = n.title;
    t->kind = n.kind;
    t->remind = n.remind;
    t->label.set_text(tab_text(*t));
    t->view.set_wrap_mode(Gtk::WRAP_WORD_CHAR);
    t->view.set_left_margin(8);
    t->view.set_right_margin(8);
    t->view.set_top_margin(6);
    t->view.get_buffer()->set_text(n.body);
    t->last = n.body;
    t->view.get_buffer()->signal_changed().connect([this, t] { edited(*t); });
    // Ctrl+click opens a web link in the default browser.
    t->view.signal_button_release_event().connect([this, t](GdkEventButton *e) {
        if (e->button != 1 || !(e->state & GDK_CONTROL_MASK)) return false;
        int bx, by;
        t->view.window_to_buffer_coords(Gtk::TEXT_WINDOW_TEXT, int(e->x), int(e->y), bx, by);
        Gtk::TextIter at;
        t->view.get_iter_at_location(at, bx, by);
        Gtk::TextIter from = at, to = at;
        while (!from.is_start()) {
            Gtk::TextIter prev = from;
            prev.backward_char();
            if (g_unichar_isspace(*prev)) break;
            from = prev;
        }
        while (!to.is_end() && !g_unichar_isspace(*to)) to.forward_char();
        std::string word = t->view.get_buffer()->get_text(from, to);
        if (word.rfind("http://", 0) == 0 || word.rfind("https://", 0) == 0)
            gtk_show_uri_on_window(GTK_WINDOW(gobj()), word.c_str(), e->time, nullptr);
        return false;
    });
    t->scroll.add(t->view);
    Gtk::Widget *page = &t->scroll;
    if (n.kind == 1) {                    // the typed text stays stored; Alt+T brings it back
        t->voice = std::make_unique<VoiceView>(app_, n.id);
        t->voice->set_group(group_);
        page = t->voice.get();
    }
    tabs_.append_page(*page, t->label);
    tabs_.set_tab_reorderable(*page, false);
    t->scroll.show_all();
    t->label.show();
    pages_.push_back(std::move(tab));
}

NoteWindow::Tab *NoteWindow::current() {
    int i = tabs_.get_current_page();
    return i >= 0 && i < int(pages_.size()) ? pages_[i].get() : nullptr;
}

void NoteWindow::edited(Tab &t) {
    Glib::ustring now = t.view.get_buffer()->get_text();
    if (!t.replaying) {
        t.undo.push_back(t.last);
        if (t.undo.size() > 200) t.undo.erase(t.undo.begin());
        t.redo.clear();
    }
    t.last = now;
    t.dirty = true;
    autosave_.disconnect();
    autosave_ = Glib::signal_timeout().connect([this] { flush(); return false; }, 400);
}

void NoteWindow::step_history(bool forward) {
    Tab *t = current();
    if (!t || !t->view.get_editable()) return;
    auto &from = forward ? t->redo : t->undo;
    auto &to = forward ? t->undo : t->redo;
    if (from.empty()) return;
    to.push_back(t->last);
    Glib::ustring text = from.back();
    from.pop_back();
    t->replaying = true;
    t->view.get_buffer()->set_text(text);
    t->replaying = false;
}

void NoteWindow::flush() {
    for (auto &t : pages_) {
        if (!t->dirty) continue;
        if (!app_.guard([&] { app_.store.save_note(t->id, t->title, t->view.get_buffer()->get_text()); }))
            return;                        // stays dirty and is retried on the next edit or close
        t->dirty = false;
    }
    update_footer();
    app_.changed();
}

void NoteWindow::update_footer() {
    Tab *t = current();
    title_.set_text(group_.name + (t ? " - " + std::string(t->kind == 1 ? "\u266a " : "") + t->title : ""));
    set_title(title_.get_text());
    if (t) {
        int64_t rem = app_.store.note(t->id).remind;
        size_t voice = app_.store.recordings_for_note(t->id).size();
        modified_.set_text("Modified: " + app_.store.note(t->id).modified.substr(5, 11) +
                           (voice ? "  \u266a" + std::to_string(voice) : "") +
                           (rem > 0 ? "  \u23f0" + when_text(rem, true) : ""));
    }
}

void NoteWindow::apply_look() {
    const Theme &th = theme_for(group_.theme);
    const Colors c = colors_for(group_);
    std::string id = "note" + std::to_string(group_.id);
    set_name(id);
    Pango::FontDescription f(group_.font);
    int size = f.get_size() > 0 ? f.get_size() / PANGO_SCALE : 11;
    std::string family = f.get_family().empty() ? "Monospace" : std::string(f.get_family());
    family.erase(std::remove(family.begin(), family.end(), '"'), family.end());
    std::string w = "#" + id;
    std::string css =
        w + " { background: " + c.paper + "; border: 2px outset " + c.ink + "; }" +
        w + " textview, " + w + " textview text { background: " + c.paper + "; color: " + c.ink +
        "; caret-color: " + c.ink + "; font-family: \"" + family + "\"; font-size: " + std::to_string(size) +
        "pt; }" +
        w + " textview text selection { background: " + c.ink + "; color: " + c.paper + "; }" +
        w + " .titlebar-lcos { background: " + th.bar + "; padding: 2px; }" +
        w + " .titlebar-lcos label { color: " + th.bar_ink + "; font-family: Monospace; font-weight: bold; }" +
        w + " .winbtn { background: #c0c0c0; border: 2px outset #e0e0e0; border-radius: 0; padding: 0 4px;"
            " min-width: 12px; min-height: 16px; box-shadow: none; }" +
        w + " .winbtn label { color: #000000; }" +
        w + " notebook, " + w + " notebook header, " + w + " notebook stack { background: " + c.paper + "; }" +
        w + " notebook tab { padding: 1px 6px; } " + w + " notebook tab label { color: " + c.ink + "; }" +
        w + " .voiceview label { color: " + c.ink + "; font-family: Monospace; }" +
        w + " .voiceview button { background: " + c.paper + "; color: " + c.ink + "; border: 2px outset " + c.ink +
            "; border-radius: 0; box-shadow: none; padding: 1px 6px; font-family: Monospace; }" +
        w + " .voiceview button label { color: " + c.ink + "; }" +
        w + " .voiceview button:disabled label { opacity: 0.4; }" +
        w + " .voiceview scale trough { background: " + c.ink + "; min-height: 3px; opacity: 0.5; }" +
        w + " .voiceview scale highlight { background: " + c.ink + "; }" +
        w + " .voiceview scale slider { background: " + c.ink + "; border-radius: 0; min-width: 8px; min-height: 14px; }" +
        w + " .foot label { color: " + c.ink + "; font-family: Monospace; font-size: 8pt; }";
    // Background image: the picture sits behind the text; the paper colour is laid over it
    // with the chosen strength so the text stays readable.
    std::string file = group_.bgimage.empty() ? "" : Glib::build_filename(app_.backgrounds_dir(), group_.bgimage);
    int pr, pg, pb;
    if (!file.empty() && Glib::file_test(file, Glib::FILE_TEST_EXISTS) && parse_hex(c.paper, pr, pg, pb)) {
        char veil[64];
        std::snprintf(veil, sizeof veil, "rgba(%d,%d,%d,%.2f)", pr, pg, pb, std::max(0, std::min(100, group_.bgdim)) / 100.0);
        std::string uri = Glib::filename_to_uri(file);
        css += w + " .bodyarea { background-color: " + c.paper + "; background-image: linear-gradient(" + veil + "," +
               veil + "), url(\"" + uri + "\"); background-size: 100% 100%, cover;"
               " background-position: 0 0, center; background-repeat: no-repeat, no-repeat; }" +
               w + " textview, " + w + " textview text, " + w + " notebook, " + w + " notebook header, " + w +
               " notebook stack, " + w + " scrolledwindow, " + w + " .voiceview { background-color: transparent;"
               " background-image: none; }";
    }
    try {
        css_->load_from_data(css);
    } catch (const Glib::Error &e) {
        g_warning("style: %s", e.what().c_str());
    }
    apply_wave();
    apply_flicker();
    set_keep_above(group_.above);
    if (group_.sticky) stick(); else unstick();
    set_opacity(group_.opacity / 100.0);
    apply_taskbar_hint();
}

void NoteWindow::apply_taskbar_hint() {
    bool hide = app_.hide_from_taskbar();
    set_skip_taskbar_hint(hide);
    set_skip_pager_hint(hide);
}

void NoteWindow::save_group() {
    app_.guard([&] { app_.store.save_group(group_); });
}

void NoteWindow::open(int64_t note_id) {
    group_.visible = true;
    std::vector<Rect> monitors;
    auto display = Gdk::Display::get_default();
    for (int i = 0; i < display->get_n_monitors(); ++i) {
        Gdk::Rectangle r;
        display->get_monitor(i)->get_workarea(r);
        monitors.push_back({r.get_x(), r.get_y(), r.get_width(), r.get_height()});
    }
    if (!get_visible()) {
        unmaximize();                     // always come back at the saved size
        group_.geom = keep_reachable(group_.geom, monitors);
        ready_ = false;
        body_.set_visible(!group_.rolled);
        resize(group_.geom.w, group_.rolled ? 1 : group_.geom.h);
        move(group_.geom.x, group_.geom.y);
        ready_ = true;
    }
    for (size_t i = 0; i < pages_.size(); ++i)
        if (pages_[i]->id == note_id) tabs_.set_current_page(int(i));
    deiconify();
    present();
    if (current()) current()->view.grab_focus();
    apply_look();
    update_footer();
    save_group();
}

void NoteWindow::hide_note() {
    flush();
    group_.visible = false;
    save_group();
    hide();
}

bool NoteWindow::on_delete_event(GdkEventAny *) {
    hide_note();
    return true;
}

bool NoteWindow::on_configure_event(GdkEventConfigure *e) {
    bool handled = Gtk::Window::on_configure_event(e);
    bool maximized = get_window() && (get_window()->get_state() & Gdk::WINDOW_STATE_MAXIMIZED);
    if (ready_ && get_visible() && !maximized) {
        int x, y, w, h;
        get_position(x, y);
        get_size(w, h);
        group_.geom.x = x;
        group_.geom.y = y;
        group_.geom.w = w;
        if (!group_.rolled) group_.geom.h = h;
        geometry_save_.disconnect();
        geometry_save_ = Glib::signal_timeout().connect([this] { save_group(); return false; }, 300);
    }
    return handled;
}

bool NoteWindow::on_button_press_event(GdkEventButton *e) {
    // Clicks that reach the window itself are on the border: resize from there.
    int w, h;
    get_size(w, h);
    bool left = e->window == get_window()->gobj() && e->x < 6, right = e->x > w - 6;
    bool top = e->y < 6, bottom = e->y > h - 6;
    if (e->button != 1 || e->window != get_window()->gobj() || !(left || right || top || bottom))
        return Gtk::Window::on_button_press_event(e);
    Gdk::WindowEdge edge = top ? (left ? Gdk::WINDOW_EDGE_NORTH_WEST : right ? Gdk::WINDOW_EDGE_NORTH_EAST
                                                                             : Gdk::WINDOW_EDGE_NORTH)
                         : bottom ? (left ? Gdk::WINDOW_EDGE_SOUTH_WEST : right ? Gdk::WINDOW_EDGE_SOUTH_EAST
                                                                                : Gdk::WINDOW_EDGE_SOUTH)
                         : left ? Gdk::WINDOW_EDGE_WEST : Gdk::WINDOW_EDGE_EAST;
    begin_resize_drag(edge, e->button, int(e->x_root), int(e->y_root), e->time);
    return true;
}

// True if the physical key is the letter, whatever the layout or Alt/AltGr does to the key value.
static bool is_letter(const GdkEventKey *e, guint letter) {
    if (gdk_keyval_to_lower(e->keyval) == letter) return true;
    GdkKeymapKey *keys = nullptr;
    gint n = 0;
    bool hit = false;
    if (gdk_keymap_get_entries_for_keyval(gdk_keymap_get_for_display(gdk_display_get_default()), letter, &keys, &n)) {
        for (gint i = 0; i < n; ++i) hit = hit || keys[i].keycode == e->hardware_keycode;
        g_free(keys);
    }
    return hit;
}

bool NoteWindow::on_key_press_event(GdkEventKey *e) {
    bool ctrl = e->state & GDK_CONTROL_MASK, shift = e->state & GDK_SHIFT_MASK;
    guint key = gdk_keyval_to_lower(e->keyval);
    if (g_getenv("LCOS_NOTES_KEYS"))
        g_printerr("key: val=%s code=%u state=0x%x\n", gdk_keyval_name(e->keyval), e->hardware_keycode, e->state);
    // Alt (Mod1) or Meta (Mod1/Mod4 on some setups) + T; Ctrl+Shift+V is the same switch.
    const bool alt = e->state & (GDK_MOD1_MASK | GDK_META_MASK | GDK_MOD5_MASK);
    if ((alt && !ctrl && is_letter(e, GDK_KEY_t)) || (ctrl && shift && is_letter(e, GDK_KEY_v))) {
        toggle_voice();
        return true;
    }
    if (e->keyval == GDK_KEY_Escape) { hide_note(); return true; }
    if (e->keyval == GDK_KEY_F2) { rename_tab(); return true; }
    if (Tab *vt = current(); vt && vt->voice && !ctrl && e->keyval == GDK_KEY_space) {
        vt->voice->toggle_play();
        return true;
    }
    if (ctrl) {
        switch (key) {
        case GDK_KEY_n: app_.new_group(); return true;
        case GDK_KEY_t: new_tab(); return true;
        case GDK_KEY_w: delete_tab(); return true;
        case GDK_KEY_s: flush(); return true;
        case GDK_KEY_f: app_.show_organizer(); return true;
        case GDK_KEY_r:
            if (Tab *vt = current(); vt && vt->voice) vt->voice->toggle_record();
            else app_.record(current() ? current()->id : 0);
            return true;
        case GDK_KEY_q: app_.quit(); return true;
        case GDK_KEY_z: step_history(shift); return true;
        case GDK_KEY_y: step_history(true); return true;
        }
    }
    return Gtk::Window::on_key_press_event(e);
}

void NoteWindow::set_rolled(bool rolled) {
    group_.rolled = rolled;
    ready_ = false;
    body_.set_visible(!rolled);
    resize(group_.geom.w, rolled ? 1 : group_.geom.h);
    ready_ = true;
    save_group();
}

bool NoteWindow::ask_text(const std::string &prompt, std::string &value) {
    Gtk::Dialog d(prompt, *this, true);
    Gtk::Entry entry;
    entry.set_text(value);
    entry.set_activates_default(true);
    d.get_content_area()->pack_start(entry, Gtk::PACK_SHRINK, 8);
    d.add_button("Cancel", Gtk::RESPONSE_CANCEL);
    d.add_button("OK", Gtk::RESPONSE_OK);
    d.set_default_response(Gtk::RESPONSE_OK);
    d.show_all_children();
    if (d.run() != Gtk::RESPONSE_OK || entry.get_text().empty()) return false;
    value = entry.get_text();
    return true;
}

void NoteWindow::new_tab() {
    flush();
    int64_t id = 0;
    if (!app_.guard([&] { id = app_.store.add_note(group_.id, "Note " + std::to_string(pages_.size() + 1), ""); }))
        return;
    reload();
    tabs_.set_current_page(int(pages_.size()) - 1);
    if (current()) current()->view.grab_focus();
    app_.changed();
}

// Retro effects are painted over the finished window, so no widget exists that could catch clicks.
bool NoteWindow::on_draw(const Cairo::RefPtr<Cairo::Context> &cr) {
    bool handled = Gtk::Window::on_draw(cr);
    if (flicker_level_ <= 0 && !group_.scanlines) return handled;
    int x = 0, y = 0;
    if (!body_.translate_coordinates(*this, 0, 0, x, y)) return handled;
    const int w = body_.get_allocated_width(), h = body_.get_allocated_height();
    cr->save();
    cr->rectangle(x, y, w, h);
    cr->clip();
    if (flicker_level_ > 0) {
        cr->set_source_rgba(0, 0, 0, flicker_level_);
        cr->paint();
    }
    if (group_.scanlines) {                                  // dark line on every third pixel row
        cr->set_source_rgba(0, 0, 0, 0.32);
        for (int row = y + 1; row < y + h; row += 3) cr->rectangle(x, row, w, 1);
        cr->fill();
    }
    cr->restore();
    return handled;
}

void NoteWindow::apply_flicker() {
    flicker_tick_.disconnect();
    flicker_level_ = 0;
    queue_draw();
    if (!group_.flicker) return;
    flicker_tick_ = Glib::signal_timeout().connect([this] {
        double target = (g_random_int_range(0, 100) < 12) ? g_random_double_range(0.10, 0.22)
                                                           : g_random_double_range(0.0, 0.06);
        flicker_level_ = flicker_level_ * 0.4 + target * 0.6;
        queue_draw();
        return true;
    }, 70);
}

std::string NoteWindow::tab_text(const Tab &t) const {
    return std::string(t.kind == 1 ? "\u266a " : "") + (t.remind > 0 ? "\u23f0 " : "") + t.title;
}

void NoteWindow::alert() {
    open(0);
    present();
    set_urgency_hint(true);
    set_keep_above(true);                 // stays on top for a few seconds so it cannot be missed
    alert_end_.disconnect();
    alert_end_ = Glib::signal_timeout().connect([this] {
        set_urgency_hint(false);
        set_keep_above(group_.above);
        return false;
    }, 8000);
    reload();
}

void NoteWindow::remind_dialog() {
    Tab *t = current();
    if (!t) return;
    int64_t id = t->id;
    Gtk::Dialog d("Remind me", *this, true);
    Gtk::Box col(Gtk::ORIENTATION_VERTICAL, 6), quick, clock;
    Gtk::Label info(t->remind > 0 ? "Reminder set for " + when_text(t->remind) : "No reminder set");
    Gtk::Calendar cal;
    Gtk::SpinButton hour, minute;
    hour.set_range(0, 23);
    hour.set_increments(1, 1);
    hour.set_width_chars(2);
    minute.set_range(0, 59);
    minute.set_increments(1, 5);
    minute.set_width_chars(2);
    auto show_time = [&](Glib::DateTime dt) {
        cal.select_month(dt.get_month() - 1, dt.get_year());
        cal.select_day(dt.get_day_of_month());
        hour.set_value(dt.get_hour());
        minute.set_value(dt.get_minute());
    };
    auto now = Glib::DateTime::create_now_local();
    show_time(t->remind > 0 ? Glib::DateTime::create_now_local(static_cast<gint64>(t->remind)) : now.add_hours(1));
    auto quick_button = [&](const char *label, std::function<Glib::DateTime()> when) {
        auto *b = Gtk::manage(new Gtk::Button(label));
        b->signal_clicked().connect([&show_time, when] { show_time(when()); });
        quick.pack_start(*b, Gtk::PACK_SHRINK, 2);
    };
    auto at = [](Glib::DateTime day, int h, int m) {
        return Glib::DateTime::create_local(day.get_year(), day.get_month(), day.get_day_of_month(), h, m, 0);
    };
    quick_button("In 1 hour", [] { return Glib::DateTime::create_now_local().add_hours(1); });
    quick_button("Tomorrow 9:00", [at] { return at(Glib::DateTime::create_now_local().add_days(1), 9, 0); });
    quick_button("In 3 days, 17:00", [at] { return at(Glib::DateTime::create_now_local().add_days(3), 17, 0); });
    clock.pack_start(*Gtk::manage(new Gtk::Label("Time (24 h): ")), Gtk::PACK_SHRINK);
    clock.pack_start(hour, Gtk::PACK_SHRINK);
    clock.pack_start(*Gtk::manage(new Gtk::Label(" : ")), Gtk::PACK_SHRINK);
    clock.pack_start(minute, Gtk::PACK_SHRINK);
    col.set_border_width(8);
    col.pack_start(info, Gtk::PACK_SHRINK);
    col.pack_start(quick, Gtk::PACK_SHRINK);
    col.pack_start(cal, Gtk::PACK_SHRINK);
    col.pack_start(clock, Gtk::PACK_SHRINK);
    d.get_content_area()->pack_start(col);
    d.add_button("Cancel", Gtk::RESPONSE_CANCEL);
    auto *clear = d.add_button("Clear reminder", 100);
    clear->set_sensitive(t->remind > 0);
    d.add_button("Set reminder", Gtk::RESPONSE_OK);
    d.show_all_children();
    int r = d.run();
    if (r == 100) {
        app_.guard([&] { app_.store.set_reminder(id, 0); });
    } else if (r == Gtk::RESPONSE_OK) {
        guint y, mo, da;
        cal.get_date(y, mo, da);
        int64_t when = Glib::DateTime::create_local(int(y), int(mo) + 1, int(da), hour.get_value_as_int(),
                                                    minute.get_value_as_int(), 0).to_unix();
        d.hide();
        if (when <= Glib::DateTime::create_now_utc().to_unix()) {
            Gtk::MessageDialog m(*this, "That time has already passed. Choose a time in the future.", false,
                                 Gtk::MESSAGE_WARNING);
            m.run();
            return;
        }
        app_.guard([&] { app_.store.set_reminder(id, when); });
    } else {
        return;
    }
    flush();
    reload();
}

void NoteWindow::apply_wave() {
    for (auto &t : pages_)
        if (t->voice) t->voice->set_group(group_);
}

void NoteWindow::toggle_voice() {
    Tab *t = current();
    if (!t) return;
    if (t->voice && t->voice->busy()) {
        Gtk::MessageDialog d(*this, "Stop the recording first (Stop button), then switch.", false, Gtk::MESSAGE_INFO);
        d.run();
        return;
    }
    if (t->voice) t->voice->stop();
    flush();
    if (app_.guard([&] { app_.store.set_note_kind(t->id, t->kind == 1 ? 0 : 1); })) reload();
}

void NoteWindow::rename_tab() {
    Tab *t = current();
    if (!t) return;
    std::string name = t->title;
    if (!ask_text("Rename note", name)) return;
    t->title = name;
    t->label.set_text(tab_text(*t));
    t->dirty = true;
    flush();
}

void NoteWindow::rename_group() {
    std::string name = group_.name;
    if (!ask_text("Rename window", name)) return;
    group_.name = name;
    save_group();
    update_footer();
}

void NoteWindow::delete_tab() {
    Tab *t = current();
    if (!t || !confirm(*this, "Move \"" + t->title + "\" to the Trash?")) return;
    flush();
    int64_t id = t->id;
    if (!app_.guard([&] { app_.store.trash_note(id); })) return;
    reload();
    app_.changed();
    if (pages_.empty()) hide_note();
}

void NoteWindow::move_tab(int64_t group_id) {
    Tab *t = current();
    if (!t) return;
    flush();
    int64_t id = t->id;
    if (!app_.guard([&] { app_.store.move_note(id, group_id); })) return;
    reload();
    app_.reload_group(group_id);
    if (pages_.empty()) hide_note();
}

void NoteWindow::pick_colour(bool ink) {
    Gtk::ColorChooserDialog d(ink ? "Text colour" : "Paper colour");
    d.set_transient_for(*this);
    d.set_modal(true);
    d.set_use_alpha(false);
    Colors now = colors_for(group_);
    d.set_rgba(Gdk::RGBA(ink ? now.ink : now.paper));
    if (d.run() != Gtk::RESPONSE_OK) return;
    Gdk::RGBA c = d.get_rgba();
    std::string hex = hex_of(int(c.get_red() * 255 + 0.5), int(c.get_green() * 255 + 0.5), int(c.get_blue() * 255 + 0.5));
    (ink ? group_.ink : group_.paper) = hex;
    save_group();
    apply_look();
}

void NoteWindow::remove_image() {
    if (!group_.bgimage.empty()) g_unlink(Glib::build_filename(app_.backgrounds_dir(), group_.bgimage).c_str());
    group_.bgimage.clear();
    save_group();
    apply_look();
}

void NoteWindow::pick_image() {
    Gtk::FileChooserDialog d(*this, "Choose a background image", Gtk::FILE_CHOOSER_ACTION_OPEN);
    d.add_button("Cancel", Gtk::RESPONSE_CANCEL);
    d.add_button("Use image", Gtk::RESPONSE_OK);
    auto filter = Gtk::FileFilter::create();
    filter->set_name("Pictures");
    filter->add_pixbuf_formats();
    d.add_filter(filter);
    if (d.run() != Gtk::RESPONSE_OK) return;
    std::string src = d.get_filename();
    d.hide();
    try {
        Glib::RefPtr<Gdk::Pixbuf> test = Gdk::Pixbuf::create_from_file(src);
        if (!test) throw Glib::Error();
        auto info = Gio::File::create_for_path(src)->query_info(G_FILE_ATTRIBUTE_STANDARD_SIZE);
        if (info->get_size() > 25 * 1024 * 1024) {
            Gtk::MessageDialog m(*this, "That picture is larger than 25 MB. Please pick a smaller one.", false,
                                 Gtk::MESSAGE_WARNING);
            m.run();
            return;
        }
    } catch (const Glib::Error &) {
        Gtk::MessageDialog m(*this, "That file could not be read as a picture.", false, Gtk::MESSAGE_ERROR);
        m.run();
        return;
    }
    std::string ext = Glib::path_get_basename(src);
    ext = ext.find('.') == std::string::npos ? "img" : ext.substr(ext.rfind('.') + 1);
    std::string clean;
    for (char ch : ext) if (std::isalnum((unsigned char)ch)) clean += char(std::tolower((unsigned char)ch));
    if (clean.empty() || clean.size() > 5) clean = "img";
    std::string name = "bg-" + std::to_string(group_.id) + "-" + std::to_string(g_get_real_time() / 1000000) + "." + clean;
    try {   // keep our own copy so the picture still works if the original is moved or deleted
        Gio::File::create_for_path(src)->copy(Gio::File::create_for_path(Glib::build_filename(app_.backgrounds_dir(), name)));
    } catch (const Glib::Error &e) {
        Gtk::MessageDialog m(*this, "Could not copy the picture: " + std::string(e.what()), false, Gtk::MESSAGE_ERROR);
        m.run();
        return;
    }
    remove_image();
    group_.bgimage = name;
    save_group();
    apply_look();
}

void NoteWindow::choose_font() {
    Gtk::FontChooserDialog d("Note font", *this);
    d.set_font(group_.font);
    if (d.run() != Gtk::RESPONSE_OK) return;
    group_.font = d.get_font();
    save_group();
    apply_look();
}

void NoteWindow::choose_opacity() {
    Gtk::Dialog d("Transparency", *this, true);
    Gtk::Scale scale(Gtk::ORIENTATION_HORIZONTAL);
    scale.set_range(40, 100);
    scale.set_increments(1, 10);
    scale.set_digits(0);
    scale.set_size_request(240, -1);
    scale.set_value(group_.opacity);
    scale.signal_value_changed().connect([&] { set_opacity(scale.get_value() / 100.0); });
    d.get_content_area()->pack_start(scale, Gtk::PACK_SHRINK, 8);
    d.add_button("Cancel", Gtk::RESPONSE_CANCEL);
    d.add_button("OK", Gtk::RESPONSE_OK);
    d.show_all_children();
    if (d.run() == Gtk::RESPONSE_OK) group_.opacity = int(scale.get_value());
    set_opacity(group_.opacity / 100.0);
    save_group();
}

void NoteWindow::show_menu(const GdkEvent *event) {
    menu_ = std::make_unique<Gtk::Menu>();
    Gtk::Menu &m = *menu_;
    item(m, "_New window", [this] { app_.new_group(); });
    item(m, "New _tab", [this] { new_tab(); });
    item(m, "_Rename note…", [this] { rename_tab(); });
    item(m, "Rename _window…", [this] { rename_group(); });
    auto *move_item = item(m, "_Move note to", [] {});
    auto *sub = Gtk::manage(new Gtk::Menu());
    for (const Group &g : app_.store.groups())
        if (g.id != group_.id) {
            int64_t id = g.id;
            item(*sub, g.name, [this, id] { move_tab(id); }, false);
        }
    move_item->set_sensitive(!sub->get_children().empty());
    move_item->set_submenu(*sub);
    item(m, "_Delete note…", [this] { delete_tab(); });
    separator(m);
    item(m, "Remind _me…", [this] { remind_dialog(); });
    item(m, current() && current()->kind == 1 ? "Turn back into _text note  (Alt+T)" : "Turn into _voice note  (Alt+T)",
         [this] { toggle_voice(); });
    auto *voice = item(m, "_Voice notes", [] {});
    auto *vm = Gtk::manage(new Gtk::Menu());
    Tab *cur = current();
    int64_t note = cur ? cur->id : 0;
    item(*vm, "_Record voice note…  (Ctrl+R)", [this, note] { app_.record(note); });
    if (note) {
        auto mine = app_.store.recordings_for_note(note);
        if (!mine.empty()) separator(*vm);
        for (const Recording &r : mine) {
            int64_t id = r.id;
            item(*vm, "Play: " + r.title + " (" + (r.duration_ms ? format_time(r.duration_ms) : "--:--") + ")",
                 [this, id, note] { app_.play_recording(id, note); }, false);
        }
        if (!mine.empty()) {
            auto *det = item(*vm, "Detach from this note", [] {});
            auto *dm = Gtk::manage(new Gtk::Menu());
            for (const Recording &r : mine) {
                int64_t id = r.id;
                item(*dm, r.title, [this, note, id] {
                    if (app_.guard([&] { app_.store.detach(note, id); })) update_footer();
                }, false);
            }
            det->set_submenu(*dm);
        }
        auto *att = item(*vm, "Attach a recording", [] {});
        auto *am = Gtk::manage(new Gtk::Menu());
        int shown = 0;
        for (const Recording &r : app_.store.recordings()) {
            bool have = false;
            for (const Recording &x : mine) have = have || x.id == r.id;
            if (have || shown >= 25) continue;
            int64_t id = r.id;
            item(*am, r.title, [this, note, id] {
                if (app_.guard([&] { app_.store.attach(note, id); })) update_footer();
            }, false);
            ++shown;
        }
        att->set_sensitive(shown > 0);
        att->set_submenu(*am);
    }
    separator(*vm);
    item(*vm, "All _recordings…", [this] { app_.show_recordings(); });
    voice->set_submenu(*vm);
    separator(m);
    item(m, "_Undo", [this] { step_history(false); });
    item(m, "R_edo", [this] { step_history(true); });
    separator(m);
    auto *colour = item(m, "_Colour", [] {});
    auto *colours = Gtk::manage(new Gtk::Menu());
    for (const Theme &th : THEMES) {
        std::string key = th.key;
        item(*colours, th.label, [this, key] { group_.theme = key; save_group(); apply_look(); });
    }
    separator(*colours);
    item(*colours, "Custom _paper colour…", [this] { pick_colour(false); });
    item(*colours, "Custom _text colour…", [this] { pick_colour(true); });
    item(*colours, "_Reset custom colours", [this] { group_.paper.clear(); group_.ink.clear(); save_group(); apply_look(); });
    colour->set_submenu(*colours);
    auto *bgi = item(m, "_Background image", [] {});
    auto *bgm = Gtk::manage(new Gtk::Menu());
    item(*bgm, "_Choose image…", [this] { pick_image(); });
    auto *rm = item(*bgm, "_Remove image", [this] { remove_image(); });
    rm->set_sensitive(!group_.bgimage.empty());
    separator(*bgm);
    for (int v : {0, 25, 50, 75, 90}) {
        item(*bgm, std::string(group_.bgdim == v ? "\u2022 " : "   ") + "Paper colour over picture: " + std::to_string(v) + "%",
             [this, v] { group_.bgdim = v; save_group(); apply_look(); }, false);
    }
    bgi->set_submenu(*bgm);
    check(m, "Retro _scanlines", group_.scanlines, [this](bool on) { group_.scanlines = on; save_group(); apply_flicker(); });
    check(m, "Retro _flicker", group_.flicker, [this](bool on) { group_.flicker = on; save_group(); apply_flicker(); });
    auto *wv = item(m, "_Waveform style", [] {});
    auto *wvm = Gtk::manage(new Gtk::Menu());
    for (const WaveStyle &ws : WAVE_STYLES) {
        std::string key = ws.key;
        item(*wvm, (group_.wave == key ? "\u2022 " : "   ") + std::string(ws.label),
             [this, key] { group_.wave = key; save_group(); apply_wave(); }, false);
    }
    wv->set_submenu(*wvm);
    item(m, "_Font…", [this] { choose_font(); });
    item(m, "Trans_parency…", [this] { choose_opacity(); });
    check(m, "_Always on top", group_.above, [this](bool on) { group_.above = on; save_group(); set_keep_above(on); });
    check(m, "_Sticky (all workspaces)", group_.sticky, [this](bool on) {
        group_.sticky = on;
        save_group();
        if (on) stick(); else unstick();
    });
    check(m, "Roll _up", group_.rolled, [this](bool on) { set_rolled(on); });
    separator(m);
    item(m, "All n_otes…", [this] { app_.show_organizer(); });
    item(m, "_Hide this window", [this] { hide_note(); });
    item(m, "_Quit", [this] { app_.quit(); });
    m.attach_to_widget(*this);
    m.show_all();
    m.popup_at_pointer(event);
}
