#!/usr/bin/env bash
# Build and package from a Fedora/Nobara x86-64 toolchain.
set -euo pipefail
umask 022
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
build=${1:-"$root/build"}
output=${2:-"$build/releases"}
engine=${MECHA_HACK_XR_DIR:-"$root/../Mecha-Hack-XR"}
jobs=${CMAKE_BUILD_PARALLEL_LEVEL:-4}
[[ $(uname -m) == x86_64 ]]
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release \
    -DMECHA_HACK_XR_DIR="$engine" -DVESPER_BUILD_CONTROLS_XR=ON -DBUILD_TESTING=ON
cmake --build "$build" --parallel "$jobs"
ctest --test-dir "$build" -j "$jobs" --output-on-failure
mkdir -p -- "$output"
output=$(realpath "$output")
work=$(mktemp -d "$output/.linux-XXXXXX")
trap 'rm -rf -- "$work"' EXIT
name=vesper-ossuary-linux-x86_64
stage=$work/$name
mkdir -p "$stage"/{bin,lib}
python3 "$root/tools/stage_runtime.py" "$stage" --engine "$engine"
install -m 755 -s "$build/dungeon_xr" "$stage/bin"
install -m 755 "$root/packaging/linux/vesper-ossuary" "$stage"
install -m 644 "$root/packaging/linux/README.txt" "$stage"
libs=$(ldd "$stage/bin/dungeon_xr")
if [[ $libs == *'not found'* ]]; then
    echo "$libs" >&2
    exit 1
fi
awk '$1 ~ /^(libSDL2-|libSDL3\.|libgcc_s\.|libstdc\+\+\.|libjsoncpp\.|libopus\.|libopenxr_loader\.)/ {print $1, $3}' <<<"$libs" >"$work/libraries"
# Fedora SDL2 compatibility loads SDL3 dynamically.
sdl=$(awk '$1 ~ /^libSDL2-/ {print $3}' <<<"$libs")
if [[ -n $sdl && $libs != *libSDL3.so* ]] &&
   [[ $(rpm -qf --qf '%{NAME}' "$(realpath "$sdl")") == sdl2-compat ]]; then
    ldconfig -p | awk '$1=="libSDL3.so.0" && /x86-64/ && !seen++ {print $1, $NF} END {exit !seen}' >>"$work/libraries"
fi
while read -r soname file; do
    install -m 644 "$(realpath "$file")" "$stage/lib/$soname"
    package=$(rpm -qf --qf '%{NAME}' "$(realpath "$file")")
    case "$package" in
        libstdc++) notices=/usr/share/licenses/libgcc ;;
        openxr-libs) notices=/usr/share/licenses/openxr ;;
        *) notices=/usr/share/licenses/$package ;;
    esac
    mkdir -p "$stage/licenses/$package"
    cp -RL "$notices/." "$stage/licenses/$package/"
done <"$work/libraries"
find "$stage" -type d -exec chmod 755 {} +
find "$stage" -type f ! -path "$stage/bin/dungeon_xr" ! -path "$stage/vesper-ossuary" -exec chmod 644 {} +
epoch=${SOURCE_DATE_EPOCH:-$(git -C "$root" log -1 --format=%ct)}
tar -C "$work" --sort=name --mtime="@$epoch" --owner=0 --group=0 --numeric-owner \
    -cf - "$name" | gzip -n > "$work/$name.tar.gz"
chmod 644 "$work/$name.tar.gz"
mv -f "$work/$name.tar.gz" "$output/$name.tar.gz"
echo "$output/$name.tar.gz"
