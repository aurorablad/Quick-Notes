# Privacy and network

- Quick Notes opens **no network connections**. It has no account, update check, telemetry, crash reporting or AI.
  The program is not linked against any network library (checked with `ldd`; see scripts/release-check.sh).
- Your data stays in the folder described in DATABASE.md. The program only reads other places when you ask:
  the Xfce Notes import (`~/.local/share/notes`), files you choose for import/background/restore.
- The **microphone** is used only while a recording is running and is released when it stops.
- The one web-related feature: Ctrl+click on an address inside a note hands it to your default browser.
  Quick Notes itself makes no request.
- Recordings and the database are readable only by your user (folder mode 0700).
- Backups and exports are plain files: they are as private as the place you put them. They are **not encrypted**.
