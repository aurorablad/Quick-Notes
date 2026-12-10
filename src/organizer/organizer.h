// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/app.h"

// The "All notes" window: search, trash and settings.
class Organizer : public Gtk::Window {
public:
    explicit Organizer(App &app);
    void refresh();

private:
    struct Columns : Gtk::TreeModel::ColumnRecord {
        Columns() { add(id); add(title); add(window); add(modified); }
        Gtk::TreeModelColumn<int64_t> id;
        Gtk::TreeModelColumn<Glib::ustring> title, window, modified;
    } cols_;
    App &app_;
    Gtk::Box box_{Gtk::ORIENTATION_VERTICAL, 6}, buttons_{Gtk::ORIENTATION_HORIZONTAL, 6};
    Gtk::SearchEntry search_;
    Gtk::CheckButton trash_{"Show Trash"}, autostart_{"Start at login"}, taskbar_{"Hide notes from taskbar"};
    Gtk::ScrolledWindow scroll_;
    Gtk::TreeView view_;
    Glib::RefPtr<Gtk::ListStore> model_;
    Gtk::MenuButton data_{};
    Gtk::Menu data_menu_;
    Gtk::ComboBoxText format_;
    Gtk::Button open_{"Open"}, restore_{"Restore"}, delete_{"Delete"};
    int64_t selected();
    void activate_selected();
    void delete_selected();
    void do_backup();
    void do_restore();
    void do_export();
    void do_import();
};
