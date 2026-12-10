# Building

Debian / Devuan / MX / Ubuntu package names:

    sudo apt-get install g++ cmake make pkg-config libgtkmm-3.0-dev libsqlite3-dev libgstreamer1.0-dev tar
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    ctest --test-dir build            # unit tests, backup/restore/export/import test, audio self-test

Run-time: `gstreamer1.0-plugins-base`, `gstreamer1.0-plugins-good`, `gstreamer1.0-pulseaudio` (or pipewire-pulse),
`libvorbis0a` and `libvorbisenc2`.

AppImage (needs appimagetool and the type2 runtime):

    sh scripts/build-appimage.sh /path/to/appimagetool /path/to/runtime-x86_64

Release checks (versions, names, no network libraries, tests, AppImage runs, checksums):

    sh scripts/release-check.sh [AppImage-file]

The AppImage uses the host's GTK, GStreamer and PulseAudio libraries, so it is small (~1 MB) but needs a host
as new as the build machine's glibc requirement (see COMPATIBILITY.md).

## Native install (without the AppImage)

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local
    cmake --build build
    sudo cmake --install build        # installs quick-notes, the .desktop entry and the icon

Remove it again with `sudo xargs rm < build/install_manifest.txt`.
