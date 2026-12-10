# Data storage

Everything is in `~/.local/share/lcos-notes/` (the folder name was kept from the early test builds so that
existing data keeps working):

| Path | Content |
|---|---|
| `notes.db` (+ `-wal`, `-shm`) | SQLite database: windows, notes, settings, recordings list, reminders |
| `recordings/` | voice recordings (`.ogg` / `.wav`), mode 0700 |
| `backgrounds/` | copies of chosen background pictures |
| `before-restore-<date>/` | data kept by a restore (delete when you no longer need it) |

Also: `~/.config/autostart/lcos-notes.desktop` when "Start at login" is ticked.

**Safety:** SQLite in WAL mode with `synchronous=FULL`; edits are written 0.4 s after typing stops and on close;
a forced kill loses at most the last fraction of a second of typing. Schema changes are done by numbered
migrations (`PRAGMA user_version`, currently 5) inside a transaction; a database made by a *newer* program is
refused rather than damaged. Trash is a flag on the note; "Delete forever" removes the row.

**Tables:** `groups` (window: name, colour, font, position, size, flags, wave style, custom colours, background,
effects), `notes` (title, text, position, modified, deleted, kind text/voice, reminder time), `settings`,
`recordings` (title, file, duration), `note_recordings` (which recording belongs to which note).
Deleting a note keeps its recordings in the library.
