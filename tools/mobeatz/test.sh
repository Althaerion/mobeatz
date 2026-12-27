#!/bin/bash
# Tests and screenshots of Mobeatz in a container: needs only Docker and git (Windows: Git Bash).
set -uo pipefail

usage() {
    cat << 'USAGE'
tools/mobeatz/test.sh <command>

  all [folder]               everything: linux and android
  linux [folder]             tests of Mobeatz, tests of QZ, QML tests, tests of these tools;
                             with a folder, the screenshots of the Mobeatz tests go there
  mobeatz [filter]           C++ tests in tst/Mobeatz, filter as in Google Test: 'Suite.*'
  qz [filter]                C++ tests of QZ
  qml [arguments]            QML tests in tst/qml, arguments of qmltestrunner
  android [filter]           Android unit tests, filter as in Gradle: '*HealthConnectHelperTest'
  shots <folder> [filter]    Mobeatz tests, their screenshots go to the folder
  shot <page.qml> <folder> [name]   screenshots of one page, without a test
  log <name>                 full output of the last run: configure, build-library, build-tests,
                             mobeatz, qz, qml, android
  clean                      remove the volume and containers of this working copy
  clean-gone                 the same for all working copies whose folder no longer exists

MOBEATZ_VERBOSE=1 shows the full output while it runs, MOBEATZ_CCACHE names another volume
or folder for the compiler cache.
USAGE
}

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
cd "$root" || exit 1
# Git Bash would turn /work into a Windows path. Docker gets paths like D:/folder instead.
export MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*'
native() { if command -v cygpath > /dev/null; then cygpath -m "$1"; else echo "$1"; fi; }
root_path=$(native "$root")

# One volume per working copy: folder name for people, checksum of the path against mix-ups
name=$(basename "$root" | tr '[:upper:]' '[:lower:]' | tr -c 'a-z0-9\n' '-')
volume=mobeatz-work-$name-$(echo "$root_path" | cksum | cut -d ' ' -f 1)

submodule_commit() { git ls-files -s "$1" | cut -d ' ' -f 2; }

ensure_image() { # ensure_image <target>: builds the image unless this version of it exists
    local target=$1 context status
    local -a commits=("QTHTTPSERVER_COMMIT=$(submodule_commit src/qthttpserver)"
        "SMTPCLIENT_COMMIT=$(submodule_commit src/smtpclient)"
        "GOOGLETEST_COMMIT=$(submodule_commit tst/googletest)")
    # The hash ignores line endings, they differ between Windows and GitHub
    local version
    version=$( (tr -d '\r' < "$here/Dockerfile"; echo "${commits[@]}") | git hash-object --stdin | cut -c 1-12)
    image=mobeatz-$target:$version
    docker image inspect "$image" > /dev/null 2>&1 && return 0
    echo "== building the image $image, this takes some minutes once"
    context=$(mktemp -d)
    mkdir "$context/http_parser" "$context/qt_android_jar" "$context/android"
    tr -d '\r' < "$here/Dockerfile" > "$context/Dockerfile"
    cp qHttpServerBin/5.15.2/headers/* "$context/http_parser"
    cp qt-patches/android/5.15.0/jar/* "$context/qt_android_jar"
    git ls-files -z src/android | tar -c --null -T - 2> /dev/null | tar -x -C "$context/android" --strip-components=2
    # MOBEATZ_BUILD_OPTIONS: options for the cache on GitHub, split into words on purpose
    # shellcheck disable=SC2086
    docker buildx build ${MOBEATZ_BUILD_OPTIONS:-} --target "$target" -t "$image" \
        --build-arg "${commits[0]}" --build-arg "${commits[1]}" --build-arg "${commits[2]}" "$(native "$context")"
    status=$?
    rm -rf "$context"
    return $status
}

run() { # run <qt|android> <command> [arguments]
    local target=$1 volume=$volume
    shift
    # A volume of its own, so that both kinds of tests can run at the same time
    [ "$target" = qt ] || volume=$volume-$target
    ensure_image "$target" || return 1
    docker volume create --label "mobeatz.path=$root_path" "$volume" > /dev/null || return 1
    git ls-files -co --exclude-standard --eol -z -- defaults.pri src tst tests tools |
        docker run --rm -i --init --cpus 4 --memory 5g --label "mobeatz.volume=$volume" \
            -v "$root_path:/host:ro" -v "$volume:/work" -v "${MOBEATZ_CCACHE:-mobeatz-ccache}:/ccache" "${mounts[@]}" \
            -e CCACHE_DIR=/ccache -e CCACHE_MAXSIZE=4G -e CCACHE_COMPILERCHECK=content \
            -e "MOBEATZ_IMAGE=$image" -e "MOBEATZ_TARGET=$target" -e "MOBEATZ_VERBOSE=${MOBEATZ_VERBOSE:-}" \
            "$image" bash -c 'tr -d "\r" < /host/tools/mobeatz/run.sh > /tmp/run.sh && exec bash /tmp/run.sh "$@"' run "$@"
}

shots_to() { # shots_to <folder>: the tests write their screenshots there
    mkdir -p "$1" || exit 1
    mounts=(-v "$(native "$(cd "$1" && pwd)"):/out" -e MOBEATZ_SHOTS=/out)
}

remove() { # remove <volume>, with the containers that use it
    local containers
    containers=$(docker ps -aq --filter "label=mobeatz.volume=$1")
    # shellcheck disable=SC2086
    [ -z "$containers" ] || docker rm -f $containers > /dev/null
    docker volume rm "$1"
}

mounts=()
command=${1:-help}
[ $# -eq 0 ] || shift
case $command in
    all)
        [ $# -eq 0 ] || shots_to "$1"
        failed=0
        android_output=$(mktemp)
        run android android > "$android_output" 2>&1 &
        run qt linux || failed=1
        wait $! || failed=1
        cat "$android_output"
        rm -f "$android_output"
        exit $failed
        ;;
    linux)
        [ $# -eq 0 ] || shots_to "$1"
        run qt linux
        ;;
    mobeatz | qz | qml) run qt "$command" "$@" ;;
    log) run qt log "${1:?name of the log}" ;;
    android) run android android "$@" ;;
    shots)
        shots_to "${1:?folder for the screenshots}"
        run qt mobeatz "${@:2}"
        ;;
    shot)
        page=${1:?page} folder=${2:?folder for the screenshots}
        shots_to "$folder"
        run qt shot "$page" "${3:-$(basename "$page" .qml)}"
        ;;
    clean)
        for candidate in "$volume" "$volume-android"; do
            if docker volume inspect "$candidate" > /dev/null 2>&1; then remove "$candidate"; fi
        done
        ;;
    clean-gone)
        docker volume ls -q --filter label=mobeatz.path | while read -r candidate; do
            path=$(docker volume inspect -f '{{index .Labels "mobeatz.path"}}' "$candidate")
            [ -d "$path" ] || remove "$candidate"
        done
        ;;
    *)
        usage
        [ "$command" = help ]
        ;;
esac
