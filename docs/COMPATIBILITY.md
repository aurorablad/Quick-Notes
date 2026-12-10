# Compatibility

## Requirements of the AppImage
64-bit x86 Linux, **glibc 2.38 or newer** and a libstdc++ from GCC 13 or newer (the AppImage is built on Ubuntu
24.04 and uses the host's libraries), GTK 3.24, GStreamer 1.24+ with the base and good plugins and Vorbis,
PulseAudio or PipeWire's pulse service, an X11 session with a system tray for the tray icon.
Systems older than this (for example Debian 12 / glibc 2.36) cannot run the AppImage; build from source instead.

## Systems it was tried on
| System | What was verified |
|---|---|
| **LCOS 1.0.2** (Devuan excalibur, kernel 7.2.15-lunduke, Xfce 4.20, X11, 1680x1050; glibc 2.41, GTK 3.24.49, GStreamer 1.26.2, PulseAudio 17) | The project owner ran every test build from 0.1.0 to 0.4.1 here with written checklists; the final results of each were all PASS (notes, tabs, Trash, tray, colours, voice notes, waveform styles, reminders, backgrounds, scanlines/flicker). A first probe program also showed that recording and playback (Ogg and WAV) work on this machine. |
| **MX Linux** (version not recorded) | The 0.1.0 checks and the "sticky on all workspaces" option passed. |
| Ubuntu 24.04 (build machine, GTK 3.24.41, GStreamer 1.24.2) under Xvfb + xfwm4 | Automated tests and scripted UI checks (see TESTING.md). |

## Not tested
Multiple monitors; Wayland; other distributions and desktops (GNOME, KDE, ...); 32-bit or ARM; PipeWire without
the pulse service; a machine with no microphone at all beyond the error-message path; very large databases.
The new features of release 0.0.1 (backup/restore, export/import, WAV, the new name) have automated tests but had
not been tried by hand on LCOS when this was written.
