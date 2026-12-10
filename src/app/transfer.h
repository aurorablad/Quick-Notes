// SPDX-License-Identifier: GPL-3.0-or-later
// Backup / restore (one archive file) and plain-text export / import.
#pragma once
#include "database/store.h"
#include <string>

std::string data_root();                                   // the program's data folder

// Everything (notes, settings, recordings, background pictures) in one .tar.gz file.
bool make_backup(Store &store, const std::string &archive, std::string &error);
// Checks an archive and prepares it; it replaces the live data the next time the program starts.
bool stage_restore(const std::string &archive, std::string &error);
// Called before the database is opened. Returns true if a prepared restore was applied.
bool apply_staged_restore(std::string &message);

struct ExportResult { int notes = 0, recordings = 0; };
bool export_notes(Store &store, const std::string &dir, ExportResult &result, std::string &error);
struct ImportResult { int imported = 0, skipped = 0; int64_t group = 0; };
bool import_notes(Store &store, const std::string &dir, ImportResult &result, std::string &error);
