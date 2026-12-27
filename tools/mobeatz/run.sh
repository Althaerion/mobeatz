#!/bin/bash
# Runs inside the container, started by test.sh: run.sh <command> [arguments], the file list on stdin.
#   /host  the working copy, read-only      /ccache  compiler cache shared by all working copies
#   /work  volume of this working copy      /out     folder for the screenshots
set -uo pipefail

here=/host/tools/mobeatz
src=/work/src
build=/work/build
logs=/work/logs
mkdir -p "$logs"
export XDG_RUNTIME_DIR=/tmp/runtime
mkdir -m 700 "$XDG_RUNTIME_DIR"
listing=$(mktemp)
cat > "$listing"

exec 9> /work/.lock
if ! flock -n 9; then
    echo "another run of this working copy is active, waiting"
    flock 9
fi

step() { # step <name> <log> <command...>: quiet unless it fails
    local name=$1 log=$logs/$2.log start=$SECONDS
    shift 2
    if [ -n "${MOBEATZ_VERBOSE:-}" ]; then
        "$@" 2>&1 | tee "$log"
    else
        "$@" > "$log" 2>&1
    fi
    local status=$?
    if [ $status -ne 0 ]; then
        echo "== $name FAILED (exit code $status)"
        grep -F -A 6 -e 'error: ' -e 'Error: ' -e 'undefined reference' -e 'undefined symbol' -e 'What went wrong' "$log" | cut -c 1-300 | head -60
        echo "-- end of the log"
        tail -15 "$log" | cut -c 1-300
        return $status
    fi
    echo "== $name: $((SECONDS - start)) s"
}

sync_sources() {
    python3 "$here/sync.py" /host "$src" < "$listing" || exit 1
    # make does not see another compiler or other options: start over, the compiler cache is still used
    local setup
    setup="$MOBEATZ_IMAGE $(declare -f configure)"
    if [ "$MOBEATZ_TARGET" = qt ] && [ "$(cat /work/.setup 2> /dev/null)" != "$setup" ]; then
        rm -rf "$build"
        echo "$setup" > /work/.setup
    fi
}

configure() { # configure <folder below the repository> <project>
    mkdir -p "$build/$1" && cd "$build/$1" || return 1
    # Fast builds instead of fast code: no optimization and no link time optimization. Without it the
    # test programs also need the two Qt modules only the library names.
    # char is unsigned on arm64 Android and signed on x86: packets with bytes from 0x80 on have to be
    # decoded here as on the phone.
    qmake "$src/$1/$2" CONFIG+=release QMAKE_CXXFLAGS_RELEASE=-O0 QMAKE_CFLAGS_RELEASE=-O0 \
        QMAKE_CXXFLAGS+=-funsigned-char QMAKE_CFLAGS+=-funsigned-char \
        QMAKE_LFLAGS+=-fuse-ld=mold "QMAKE_AR=ar cqsT" -after "CONFIG-=ltcg optimize_full" "QT+=httpserver concurrent"
}

configure_all() {
    # qmake writes the time into qz_build_info.h, which would rebuild its users on every run
    local info=$build/src/qz_build_info.h
    [ -f "$info" ] && cp -p "$info" /tmp/info
    configure src qdomyos-zwift-lib.pro && configure tst qdomyos-zwift-tests.pro &&
        configure tst/Mobeatz mobeatz-tests.pro || return 1
    if [ -f /tmp/info ]; then cp -p /tmp/info "$info"; fi
}

build_tests() { # build_tests <folder of the test project>
    ln -sfn /opt/deps/tst/googletest "$src/tst/googletest"
    ln -sfn /opt/deps/src/smtpclient "$src/src/smtpclient"
    # Always: qmake also collects new files and the dependencies on headers
    step "configure" configure configure_all || return 1
    step "build library" build-library make -j4 -C "$build/src" || return 1
    step "build tests" build-tests make -j4 -C "$build/$1" || return 1
}

gtest() { # gtest <name> <program> <filter>
    local xml=/tmp/$1.xml
    # The program can fail because of a known failure, the report decides
    if [ -n "${MOBEATZ_VERBOSE:-}" ]; then
        "$2" --gtest_filter="$3" --gtest_output="xml:$xml" 2>&1 | tee "$logs/$1.log"
    else
        "$2" --gtest_filter="$3" --gtest_output="xml:$xml" > "$logs/$1.log" 2>&1
    fi
    if [ ! -f "$xml" ]; then
        echo "FAILED: the tests did not finish"
        tail -80 "$logs/$1.log" | cut -c 1-300
        return 1
    fi
    python3 "$here/report.py" "$here/known-failures.txt" "$xml"
}

with_display() { # A screen of its own for real OpenGL (in software), big enough for both orientations
    Xvfb :99 -screen 0 2900x2900x24 -nolisten tcp > "$logs/xvfb.log" 2>&1 &
    local xvfb=$! i
    for i in $(seq 50); do [ -S /tmp/.X11-unix/X99 ] && break; sleep 0.1; done
    DISPLAY=:99 QT_QPA_PLATFORM=xcb "$@"
    local status=$?
    kill $xvfb
    return $status
}

run_qz() {
    build_tests tst || return 1
    echo "== tests of QZ"
    cd "$src/tst" && gtest qz "$build/tst/qdomyos-zwift-tests" "${1:-*}"
}

mobeatz_shard() { # mobeatz_shard <number>: one part of the tests, with its own settings and screen
    export HOME=/tmp/shard$1 XDG_RUNTIME_DIR=/tmp/shard$1/runtime LP_NUM_THREADS=1
    export GTEST_TOTAL_SHARDS=$shards GTEST_SHARD_INDEX=$1
    mkdir -p "$HOME" && mkdir -m 700 "$XDG_RUNTIME_DIR"
    xvfb-run -n $((100 + $1)) -e "$logs/xvfb-$1.log" -s "-screen 0 2900x2900x24 -nolisten tcp" \
        env QT_QPA_PLATFORM=xcb "$build/tst/Mobeatz/mobeatz-tests" --gtest_output="xml:/tmp/mobeatz-$1.xml" \
        > "$logs/mobeatz-$1.log" 2>&1
}

run_mobeatz_parallel() { # All tests, spread over several processes
    local shards=4 start=$SECONDS i missing=0 xml=()
    cd "$src/tst" || return 1
    for i in $(seq 0 $((shards - 1))); do (mobeatz_shard "$i") & done
    wait
    for i in $(seq 0 $((shards - 1))); do
        if [ -f "/tmp/mobeatz-$i.xml" ]; then
            xml+=("/tmp/mobeatz-$i.xml")
        else
            echo "FAILED: part $i of the tests did not finish"
            tail -80 "$logs/mobeatz-$i.log" | cut -c 1-300
            missing=1
        fi
    done
    cat "$logs"/mobeatz-[0-9].log > "$logs/mobeatz.log"
    echo "== tests of Mobeatz: $((SECONDS - start)) s"
    [ ${#xml[@]} -gt 0 ] && python3 "$here/report.py" "$here/known-failures.txt" "${xml[@]}" && [ $missing -eq 0 ]
}

run_mobeatz() {
    build_tests tst/Mobeatz || return 1
    if [ -z "${1:-}${MOBEATZ_VERBOSE:-}" ]; then
        run_mobeatz_parallel
        return
    fi
    echo "== tests of Mobeatz"
    cd "$src/tst" && with_display gtest mobeatz "$build/tst/Mobeatz/mobeatz-tests" "${1:-*}"
}

run_shot() { # run_shot <page> <name>
    build_tests tst/Mobeatz || return 1
    local page=$1
    [ -f "$src/$page" ] && page=$src/$page
    with_display "$build/tst/Mobeatz/mobeatz-tests" --shot "$page" "$2"
}

run_qml() {
    echo "== QML tests of QZ"
    cd "$src" || return 1
    QT_QPA_PLATFORM=offscreen QT_QUICK_CONTROLS_STYLE=Material QT_QUICK_BACKEND=software \
        qmltestrunner -input tst/qml -o /tmp/qml.xml,junitxml -o "$logs/qml.log",txt "$@"
    python3 "$here/report.py" "$here/known-failures.txt" /tmp/qml.xml
}

run_tools() {
    cd "$src" && step "tests of the test tools" tools \
        python3 -m unittest tests/test_mobeatz_sync.py tests/test_mobeatz_report.py
}

run_android() {
    local project=$src/src/android filter=()
    [ -n "${1:-}" ] && filter=(--tests "$1")
    mkdir -p /work/gradle
    # The file of the user wins over the one of the project, which allows 4 GB
    printf '%s\n' org.gradle.jvmargs=-Xmx2g kotlin.compiler.execution.strategy=in-process \
        org.gradle.workers.max=4 org.gradle.caching=true > /work/gradle/gradle.properties
    rm -rf "$project/build/test-results"
    step "Android unit tests" android gradle -g /work/gradle --no-daemon --console=plain -p "$project" \
        testDebugUnitTest --continue "${filter[@]}"
    local status=$? results=("$project"/build/test-results/testDebugUnitTest/*.xml)
    [ -f "${results[0]}" ] || return 1
    python3 "$here/report.py" "$here/known-failures.txt" "${results[@]}" || return 1
    # Failed without a failed test
    if [ $status -ne 0 ] && ! grep -q -F 'There were failing tests' "$logs/android.log"; then return 1; fi
}

command=$1
shift
case $command in log | shell) ;; *) sync_sources ;; esac
case $command in
    qz) run_qz "$@" ;;
    mobeatz) run_mobeatz "$@" ;;
    shot) run_shot "$@" ;;
    qml) run_qml "$@" ;;
    linux)
        failed=0
        run_tools || failed=1
        run_qml || failed=1
        run_mobeatz || failed=1
        run_qz || failed=1
        exit $failed
        ;;
    android) run_android "$@" ;;
    log) cat "$logs/$1.log" ;;
    shell) bash -c "$*" ;;
    *) echo "unknown command $command"; exit 2 ;;
esac
