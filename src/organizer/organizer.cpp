// SPDX-License-Identifier: GPL-3.0-or-later
#include "organizer/organizer.h"
#include "app/transfer.h"
#include <glib/gstdio.h>

Organizer::Organizer(App &app) : app_(app) {
    set_title("Quick Notes - All Notes");
    set_default_size(520, 380);
    set_border_width(8);
    model_ = Gtk::ListStore::create(cols_);
    view_.set_model(model_);
    view_.append_column("Note", cols_.title);
    view_.append_column("Window", cols_.window);
    view_.append_column("Modified", cols_.modified);
    view_.get_column(0)->set_expand(true);
    view_.signal_row_activated().connect([this](const Gtk::TreeModel::Path &, Gtk::TreeViewColumn *) {
        activate_selected();
    });
    scroll_.add(view_);
    search_.set_placeholder_text("Search titles and text");
    search_.signal_search_changed().connect([this] { refresh(); });
    trash_.signal_toggled().connect([this] { refresh(); });
    autostart_.set_active(app_.autostart());
    autostart_.signal_toggled().connect([this] { app_.set_autostart(autostart_.get_active()); });
    taskbar_.set_active(app_.hide_from_taskbar());
    taskbar_.signal_toggled().connect([this] { app_.set_hide_from_taskbar(taskbar_.get_active()); });

    auto *add = Gtk::manage(new Gtk::Button("New window"));
    add->signal_clicked().connect([this] { app_.new_group(); });
    auto *all = Gtk::manage(new Gtk::Button("Show all"));
    all->signal_clicked().connect([this] { app_.show_all(); });
    auto *rec = Gtk::manage(new Gtk::Button("Recordings"));
    rec->signal_clicked().connect([this] { app_.show_recordings(); });
    auto *import = Gtk::manage(new Gtk::Button("Import Xfce notes"));
    import->signal_clicked().connect([this] {
        int n = app_.import_xfce();
        Gtk::MessageDialog d(*this, "Imported " + std::to_string(n) + " note(s). The originals were not changed.");
        d.run();
    });
    open_.signal_clicked().connect([this] { activate_selected(); });
    restore_.signal_clicked().connect([this] {
        int64_t id = selected();
        if (!id) return;
        if (!app_.guard([&] { app_.store.restore_note(id); })) return;
        int64_t group = app_.store.note(id).group_id;
        app_.reload_group(group);
        app_.open_group(group, id);
        refresh();
    });
    delete_.signal_clicked().connect([this] { delete_selected(); });
    for (Gtk::Button *b : {add, &open_, &restore_, &delete_, all, rec, import})
        buttons_.pack_start(*b, Gtk::PACK_SHRINK);
    // Backup, restore, export, import
    data_.set_label("Backup and export");
    auto menu_item = [this](const char *label, void (Organizer::*fn)()) {
        auto *m = Gtk::manage(new Gtk::MenuItem(label));
        m->signal_activate().connect(sigc::mem_fun(*this, fn));
        data_menu_.append(*m);
    };
    menu_item("Back up everything to a file...", &Organizer::do_backup);
    menu_item("Restore from a backup file...", &Organizer::do_restore);
    data_menu_.append(*Gtk::manage(new Gtk::SeparatorMenuItem()));
    menu_item("Export notes as text files...", &Organizer::do_export);
    menu_item("Import text files...", &Organizer::do_import);
    data_menu_.show_all();
    data_.set_popup(data_menu_);
    buttons_.pack_start(data_, Gtk::PACK_SHRINK);
    format_.append("ogg", "Ogg Vorbis (small files)");
    format_.append("wav", "WAV (uncompressed, about 5 MB per minute)");
    format_.set_active_id(app_.recording_format());
    format_.signal_changed().connect([this] { app_.set_recording_format(format_.get_active_id()); });
    auto *format_row = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, 6));
    format_row->pack_start(*Gtk::manage(new Gtk::Label("Save new voice recordings as:")), Gtk::PACK_SHRINK);
    format_row->pack_start(format_, Gtk::PACK_SHRINK);

    box_.pack_start(search_, Gtk::PACK_SHRINK);
    box_.pack_start(scroll_);
    box_.pack_start(buttons_, Gtk::PACK_SHRINK);
    box_.pack_start(trash_, Gtk::PACK_SHRINK);
    box_.pack_start(autostart_, Gtk::PACK_SHRINK);
    box_.pack_start(taskbar_, Gtk::PACK_SHRINK);
    box_.pack_start(*format_row, Gtk::PACK_SHRINK);
    add_events(Gdk::KEY_PRESS_MASK);
    Gtk::Window::add(box_);
    box_.show_all();
    refresh();
}

void Organizer::refresh() {
    int64_t keep = selected();
    model_->clear();
    bool trash = trash_.get_active();
    for (const Note &n : app_.store.search(search_.get_text(), trash)) {
        auto row = *model_->append();
        row[cols_.id] = n.id;
        row[cols_.title] = n.title;
        row[cols_.window] = app_.store.group(n.group_id).name;
        row[cols_.modified] = n.modified;
        if (n.id == keep) view_.get_selection()->select(row);
    }
    open_.set_sensitive(!trash);
    restore_.set_sensitive(trash);
    delete_.set_label(trash ? "Delete forever" : "Delete");
}

int64_t Organizer::selected() {
    auto it = view_.get_selection()->get_selected();
    return it ? int64_t((*it)[cols_.id]) : 0;
}

void Organizer::activate_selected() {
    int64_t id = selected();
    if (id && !trash_.get_active()) app_.open_group(app_.store.note(id).group_id, id);
}

void Organizer::delete_selected() {
    int64_t id = selected();
    if (!id) return;
    Note n = app_.store.note(id);
    bool forever = trash_.get_active();
    if (!confirm(*this, forever ? "Permanently delete \"" + n.title + "\"? This cannot be undone."
                                : "Move \"" + n.title + "\" to the Trash?"))
        return;
    app_.flush();
    app_.guard([&] { forever ? app_.store.purge_note(id) : app_.store.trash_note(id); });
    app_.reload_group(n.group_id);
    refresh();
}

namespace {
void say(Gtk::Window &parent, const std::string &text, Gtk::MessageType type = Gtk::MESSAGE_INFO) {
    Gtk::MessageDialog d(parent, text, false, type);
    d.run();
}
}  // namespace

void Organizer::do_backup() {
    Gtk::FileChooserDialog d(*this, "Save a backup", Gtk::FILE_CHOOSER_ACTION_SAVE);
    d.add_button("Cancel", Gtk::RESPONSE_CANCEL);
    d.add_button("Save", Gtk::RESPONSE_OK);
    d.set_do_overwrite_confirmation(true);
    d.set_current_name("QuickNotes-backup-" + Glib::DateTime::create_now_local().format("%Y%m%d-%H%M%S") + ".tar.gz");
    if (d.run() != Gtk::RESPONSE_OK) return;
    std::string path = d.get_filename();
    d.hide();
    app_.flush();
    std::string err;
    if (make_backup(app_.store, path, err)) say(*this, "Backup saved:\n" + path);
    else say(*this, "The backup failed.\n" + err, Gtk::MESSAGE_ERROR);
}

void Organizer::do_restore() {
    Gtk::FileChooserDialog d(*this, "Choose a backup to restore", Gtk::FILE_CHOOSER_ACTION_OPEN);
    d.add_button("Cancel", Gtk::RESPONSE_CANCEL);
    d.add_button("Choose", Gtk::RESPONSE_OK);
    if (d.run() != Gtk::RESPONSE_OK) return;
    std::string path = d.get_filename();
    d.hide();
    std::string err;
    if (!stage_restore(path, err)) {
        say(*this, "That backup cannot be used. Nothing was changed.\n" + err, Gtk::MESSAGE_ERROR);
        return;
    }
    if (!confirm(*this, "The backup is valid. Restoring replaces ALL current notes and recordings with the backup. "
                        "Your current data is kept in a before-restore folder.\n\nQuick Notes will close now; start it "
                        "again to finish the restore. Continue?")) {
        g_unlink(Glib::build_filename(data_root(), "restore-staging", "READY").c_str());   // cancelled: do not apply
        return;
    }
    app_.quit();
}

void Organizer::do_export() {
    Gtk::FileChooserDialog d(*this, "Choose where to put the exported notes", Gtk::FILE_CHOOSER_ACTION_SELECT_FOLDER);
    d.add_button("Cancel", Gtk::RESPONSE_CANCEL);
    d.add_button("Export here", Gtk::RESPONSE_OK);
    if (d.run() != Gtk::RESPONSE_OK) return;
    std::string base = d.get_filename();
    d.hide();
    std::string dir = Glib::build_filename(base, "QuickNotes-export-" + Glib::DateTime::create_now_local().format("%Y%m%d-%H%M%S"));
    app_.flush();
    ExportResult r;
    std::string err;
    if (export_notes(app_.store, dir, r, err))
        say(*this, "Exported " + std::to_string(r.notes) + " note(s) and " + std::to_string(r.recordings) +
                       " recording(s) to:\n" + dir);
    else say(*this, "The export failed.\n" + err, Gtk::MESSAGE_ERROR);
}

void Organizer::do_import() {
    Gtk::FileChooserDialog d(*this, "Choose a folder with .txt or .md files", Gtk::FILE_CHOOSER_ACTION_SELECT_FOLDER);
    d.add_button("Cancel", Gtk::RESPONSE_CANCEL);
    d.add_button("Import", Gtk::RESPONSE_OK);
    if (d.run() != Gtk::RESPONSE_OK) return;
    std::string dir = d.get_filename();
    d.hide();
    ImportResult r;
    std::string err;
    if (!import_notes(app_.store, dir, r, err)) {
        say(*this, "Nothing was imported.\n" + err, Gtk::MESSAGE_ERROR);
        return;
    }
    app_.changed();
    if (r.group) app_.open_group(r.group);
    say(*this, "Imported " + std::to_string(r.imported) + " note(s) into a new window." +
                   (r.skipped ? "\nSkipped " + std::to_string(r.skipped) + " file(s) that were too large or not text." : "") +
                   "\nThe original files were not changed.");
}
