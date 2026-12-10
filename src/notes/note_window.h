// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/app.h"
#include "notes/voice_view.h"

class NoteWindow : public Gtk::Window {
public:
    NoteWindow(App &app, int64_t group_id);
    ~NoteWindow() override;
    void open(int64_t note_id = 0);
    void hide_note();
    void reload();                        // re-read tabs from the database
    void flush();
    void apply_taskbar_hint();
    void refresh_footer() { update_footer(); }
    void alert();                         // a reminder fired: raise and flash this window

protected:
    bool on_delete_event(GdkEventAny *) override;
    bool on_configure_event(GdkEventConfigure *e) override;
    bool on_key_press_event(GdkEventKey *e) override;
    bool on_draw(const Cairo::RefPtr<Cairo::Context> &cr) override;
    bool on_button_press_event(GdkEventButton *e) override;

private:
    struct Tab {
        int64_t id = 0;
        std::string title;
        Gtk::ScrolledWindow scroll;
        Gtk::TextView view;
        Gtk::Label label;
        std::vector<Glib::ustring> undo, redo;
        Glib::ustring last;
        bool dirty = false, replaying = false;
        int kind = 0;                       // 1 = voice note
        int64_t remind = 0;
        std::unique_ptr<VoiceView> voice;
    };

    App &app_;
    Group group_;
    bool ready_ = false;
    Gtk::Box outer_{Gtk::ORIENTATION_VERTICAL}, bar_, body_{Gtk::ORIENTATION_VERTICAL}, foot_;
    Gtk::EventBox bar_events_;
    Gtk::Label title_, modified_;
    Gtk::Notebook tabs_;
    sigc::connection flicker_tick_;
    double flicker_level_ = 0;
    std::vector<std::unique_ptr<Tab>> pages_;
    std::unique_ptr<Gtk::Menu> menu_;
    sigc::connection alert_end_;
    sigc::connection autosave_, geometry_save_, switch_;
    Glib::RefPtr<Gtk::CssProvider> css_;

    Tab *current();
    void add_page(const Note &n);
    void apply_look();
    void save_group();
    void edited(Tab &t);
    void step_history(bool forward);
    void new_tab();
    void toggle_voice();                  // Alt+T: text note <-> voice note
    void apply_wave();
    void apply_flicker();
    void remind_dialog();
    std::string tab_text(const Tab &t) const;
    void pick_colour(bool ink);
    void pick_image();
    void remove_image();
    void rename_tab();
    void rename_group();
    void delete_tab();
    void move_tab(int64_t group_id);
    void set_rolled(bool rolled);
    void show_menu(const GdkEvent *event);
    void choose_font();
    void choose_opacity();
    void update_footer();
    bool ask_text(const std::string &prompt, std::string &value);
};
