# Known limitations (0.0.1)

- **Older systems:** the AppImage is built on Ubuntu 24.04 and needs glibc 2.38+ / libstdc++ from GCC 13.
  Debian 12 based systems (glibc 2.36) cannot run it; build from source there (docs/BUILDING.md).
- x86_64 only. X11 tested; Wayland not tested (tray icon, sticky and always-on-top depend on the desktop).
- Multiple monitors: windows are kept reachable, but a multi-monitor setup has not been tested.
- No note-level "archive": notes are either live or in the Trash. (Backup creates archive files.)
- Reminders only fire while the program runs. No sound; the window pops up and stays on top for a few seconds.
- The waveform shows loudness, not the real sample curve; no editing of recordings; no transcription.
- WAV recordings cut short by a crash may not be playable; Ogg usually is.
- Background pictures and backups are not encrypted; there is no password lock for notes.
- Backup/restore needs the `tar` program.
- Retro flicker uses some CPU while visible.
- Only the user-visible name changed to Quick Notes; internal names (data folder `lcos-notes`, `LCOS_NOTES_*`
  environment variables) kept the old name on purpose so existing data is found.
- Tested by hand on LCOS 1.0.2 and MX Linux only; see docs/TESTING.md.
