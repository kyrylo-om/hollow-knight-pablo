#!/usr/bin/env bash
# Builds the game and runs it.
#
# Usage: ./run.sh [preset] [--update]
#   preset    release (default; optimized) or debug (reloads assets/, debug overlay)
#   --update  configure again, which downloads Ember's newest main
#
# The game is compiled with the first of these that is available, and then runs on this system:
#   1. g++-16 of this system, if it is 16.2 or newer;
#   2. the Distrobox container "ember" described in README.md;
#   3. Docker, with the image built from docker/Dockerfile (several minutes the first time).
# The number of parallel compile jobs follows the free memory, because every job of GCC can
# take more than a gigabyte; set JOBS to choose it yourself.
set -euo pipefail

cd "$(dirname "$0")"
project_root="$(pwd)"

preset="release"
update=false
for argument in "$@"; do
    case "${argument}" in
        debug | release) preset="${argument}" ;;
        --update) update=true ;;
        -h | --help)
            sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *)
            echo "Unknown argument '${argument}'; see ./run.sh --help" >&2
            exit 1
            ;;
    esac
done

# One job for every 2 GB of free memory, at least one and at most one per processor
if [[ -z "${JOBS:-}" ]]; then
    free_kb="$(awk '/MemAvailable/ { print $2 }' /proc/meminfo)"
    JOBS=$((free_kb / (2 * 1024 * 1024)))
    JOBS=$((JOBS < 1 ? 1 : JOBS))
    JOBS=$((JOBS > $(nproc) ? $(nproc) : JOBS))
fi

host_compiler_works() {
    command -v g++-16 > /dev/null || return 1
    local version
    version="$(g++-16 -dumpfullversion)"
    # Older snapshots of GCC 16 fail to build Ember (see README.md)
    [[ "$(printf '%s\n' 16.2 "${version}" | sort -V | head -n 1)" == "16.2" ]]
}

has_distrobox() {
    command -v distrobox > /dev/null &&
        distrobox list 2> /dev/null | awk -F'|' '{ gsub(/ /, "", $2); print $2 }' | grep -qx ember
}

# Runs a command in a container made from docker/Dockerfile. Inside it, build/ is build/docker/
# of this folder, so its builds never mix with those of a compiler on this system.
in_docker() {
    local image="pablo-dev:gcc16"
    docker build --quiet --tag "${image}" docker > /dev/null
    mkdir -p build/docker
    docker run --rm --init \
        --user "$(id -u):$(id -g)" --env HOME=/tmp \
        --volume "${project_root}:${project_root}" \
        --volume "${project_root}/build/docker:${project_root}/build" \
        --workdir "${project_root}" \
        "${image}" "$@"
}

if host_compiler_works; then
    echo "Building with g++-16 of this system"
    run_build() { "$@"; }
    build_dir="build/${preset}"
elif has_distrobox; then
    echo "Building in the Distrobox container 'ember'"
    run_build() { distrobox enter ember -- "$@"; }
    build_dir="build/${preset}"
elif command -v docker > /dev/null; then
    echo "Building in Docker"
    run_build() { in_docker "$@"; }
    build_dir="build/docker/${preset}"
else
    echo "No way to build the game: it needs g++-16 16.2 or newer, the Distrobox container" >&2
    echo "'ember' or Docker. README.md, 'Building and running', shows how to set them up." >&2
    exit 1
fi

if [[ "${update}" == true ]]; then
    # CMake downloads Ember again only when the stamp of its last update is missing
    rm -f "${build_dir}/CMakeFiles/fc-stamp/ember/update.stamp"
fi
if [[ "${update}" == true || ! -f "${build_dir}/CMakeCache.txt" ]]; then
    run_build cmake --preset "${preset}"
fi
run_build nice cmake --build --preset "${preset}" --parallel "${JOBS}"

game="${build_dir}/game/game"
if [[ ! -x "${game}" ]]; then
    echo "The build finished, but there is no game at ${game}" >&2
    exit 1
fi
exec "${game}"
