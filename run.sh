#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
build_dir="${BUILD_DIR:-build}"
# CMake caches absolute paths. If the project was moved, retain the old build
# (including any downloaded dependencies) and choose a fresh build directory.
base_build_dir="$build_dir"
source_dir="$(pwd -P)"
relocated=0
while [[ -f "$build_dir/CMakeCache.txt" ]]; do
    cached_source="$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$build_dir/CMakeCache.txt")"
    cached_build="$(sed -n 's/^CMAKE_CACHEFILE_DIR:INTERNAL=//p' "$build_dir/CMakeCache.txt")"
    if [[ "$cached_source" == "$source_dir" && "$cached_build" == "$(realpath -m -- "$build_dir")" ]]; then
        break
    fi
    (( relocated += 1 ))
    build_dir="${base_build_dir}.relocated-${relocated}"
done
if (( relocated > 0 )); then
    printf 'CMake cache belongs to another path; using %s (old build kept).\n' "$build_dir" >&2
fi
args=(-S . -B "$build_dir" -DCMAKE_BUILD_TYPE=Release)
if [[ -n "${QT_ROOT:-}" ]]; then
    args+=(-DCMAKE_PREFIX_PATH="$QT_ROOT")
fi
if [[ -n "${MAVLINK_INCLUDE_DIR:-}" ]]; then
    args+=(-DMAVLINK_INCLUDE_DIR="$MAVLINK_INCLUDE_DIR")
fi
cmake "${args[@]}"
cmake --build "$build_dir" --parallel
exec "$build_dir/arduplanner" "$@"
