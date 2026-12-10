# Testing

## Automated (run by `ctest`, and by scripts/release-check.sh)
- `test-store` (unit): notes, windows, search, Trash/restore/purge, moving notes, recordings and their links,
  voice-note kind, waveform style, colours, backgrounds, effects, reminders, and upgrading a version-1
  database through every later schema version without losing notes.
- `transfer` (integration, scripts: tests/integration/test_transfer.sh): import (including short names and a
  non-UTF-8 file), backup, archive contents, export, **destroy the data then restore from the archive** and check
  notes, a recording and a picture come back, the before-restore folder, refusal of a text file, a foreign
  archive and a path-escaping archive (data unchanged afterwards), and the audio self-test in Ogg and WAV
  (records a generated tone with a pause, plays it, checks position and level updates).

## Scripted desktop checks (done by the developer on Ubuntu 24.04, Xvfb + xfwm4 + xdotool; not part of ctest)
Typing and autosave, kill -9 safety, tabs, Alt+T / button / Ctrl+Shift+V, recording and playback by mouse and
keyboard, wave styles and colours (screenshots), reminders firing on a timer and at start-up, backgrounds, effects
not blocking clicks, the All notes window. These were run during development and repeated for bugs; the scripts
are not kept in the repository.

## Manual (by the project owner, on real machines)
Written checklists for each test build (0.1.0 ... 0.4.1) were filled in on LCOS 1.0.2; final results all PASS.
Bugs they found and that were fixed: tray show/hide maximising a note, Trash not showing a note, the Alt+T key
not reaching the program on real keyboards (a title-bar button and Ctrl+Shift+V were added), and mouse clicks being
swallowed by the retro-effect layer.

## Not tested
See COMPATIBILITY.md ("Not tested") and KNOWN_LIMITATIONS.md. In particular: the real microphone on machines other
than the owner's, long-term use (days) of reminders and flicker, accessibility tools, Wayland.
