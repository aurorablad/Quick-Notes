# Changelog

## 0.0.1 - first release as Quick Notes
Renamed from "LCOS Notes". The data folder (`~/.local/share/lcos-notes`) keeps its old name so existing
notes, recordings and settings are found without any step.
- New: backup and restore of everything as one `.tar.gz` file.
- New: export notes as plain text files; import `.txt` / `.md` files as notes.
- New: WAV as an alternative to Ogg Vorbis for new voice recordings.
- New: command-line `--backup`, `--restore`, `--export`, `--import` (for scripts and testing).
- Recovery of unfinished recordings now also covers WAV and ignores empty leftovers.
- Documentation rewritten and completed; release check script.

## Development builds (named "LCOS Notes", numbered before the release numbering restarted)
- 0.4.1: fixed tabs and voice buttons ignoring the mouse (the retro-effect layer took the clicks); reminders for text and voice notes.
- 0.4.0: Retro Term Purple; retro scanlines and flicker; custom colours; image backgrounds.
- 0.3.1: voice-note switch also by title-bar button and Ctrl+Shift+V; key debugging option.
- 0.3.0: voice notes with Alt+T, theme-coloured waveform, five waveform styles.
- 0.2.0: voice recorder, playback, recordings library, attach recordings to notes.
- 0.1.1: fixed a tray show/hide size problem and Trash; 0.1.0: first note windows, tabs, Trash, tray.
