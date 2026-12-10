#!/bin/sh
# Usage: build-appimage.sh APPIMAGETOOL RUNTIME   (run from the project folder)
set -e
tool=$(readlink -f "$1"); runtime=$(readlink -f "$2")
ver=$(sed -n 's/^project(quick-notes VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
(cd build && ctest --output-on-failure)
app=$(mktemp -d)/AppDir
DESTDIR="$app" cmake --install build --prefix /usr --strip
cp packaging/desktop/quick-notes.desktop resources/icons/quick-notes.svg "$app/"
ln -s usr/bin/quick-notes "$app/AppRun"
out=Quick-Notes-$ver-x86_64.AppImage
ARCH=x86_64 "$tool" --appimage-extract-and-run --no-appstream --runtime-file "$runtime" "$app" "$out"
sha256sum "$out" > "$out.sha256"
echo "built $out"
