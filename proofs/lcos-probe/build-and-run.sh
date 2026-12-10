#!/bin/sh
# Installs build tools, compiles the probe and starts it. Run as your normal user.
set -e
here=$(cd "$(dirname "$0")" && pwd)
log="$HOME/lcos-probe-build.txt"
echo "Installing build packages (asks for your sudo password)."
sudo apt-get update
sudo apt-get install g++ cmake make pkg-config libgtkmm-3.0-dev libsqlite3-dev \
    libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev
{ g++ --version | head -1; cmake --version | head -1; } > "$log"
cmake -S "$here" -B "$here/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$here/build"
exec "$here/build/lcos-probe"
