#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${FYRE_QT_BUILD_DIR:-$ROOT_DIR/build}"
QT_PREFIX="${CMAKE_PREFIX_PATH:-/opt/homebrew}"
APP_BIN="$BUILD_DIR/app/FyreQtShowcase"

configure_if_needed() {
    if [[ ! -f "$BUILD_DIR/build.ninja" ]]; then
        cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -G Ninja -DCMAKE_PREFIX_PATH="$QT_PREFIX"
    fi
}

cmd_build() {
    configure_if_needed
    cmake --build "$BUILD_DIR"
}

cmd_test() {
    cmd_build
    ctest --test-dir "$BUILD_DIR" --output-on-failure
}

cmd_run() {
    cmd_build
    exec "$APP_BIN" "$@"
}

cmd_screenshot() {
    local route="/counter"
    local theme="tokyo-night"
    local target="omarchy"
    local out_path="/tmp/fyre-qt.png"
    local width="1280"
    local height="820"
    local extra_args=()

    while [[ $# -gt 0 ]]; do
        case "$1" in
            --route)
                route="$2"
                shift 2
                ;;
            --theme)
                theme="$2"
                shift 2
                ;;
            --target)
                target="$2"
                shift 2
                ;;
            --out|--screenshot)
                out_path="$2"
                shift 2
                ;;
            --width)
                width="$2"
                shift 2
                ;;
            --height)
                height="$2"
                shift 2
                ;;
            --inspector)
                extra_args+=("--inspector")
                shift
                ;;
            *)
                extra_args+=("$1")
                shift
                ;;
        esac
    done

    cmd_build
    exec "$APP_BIN" \
        --route "$route" \
        --theme "$theme" \
        --target "$target" \
        --width "$width" \
        --height "$height" \
        --screenshot "$out_path" \
        "${extra_args[@]}"
}

usage() {
    cat <<EOF
Usage: $(basename "$0") <command> [options]

Commands:
  build                                           Configure (Ninja) and build all targets
  test                                            Build and run all QTest / CTest suites
  run [--route /vss] [--theme tokyo-night] [...]  Launch FyreQtShowcase desktop app
  screenshot --route /vss --out /tmp/fyre-qt.png  Render a route and capture a PNG screenshot

Themes:
  tokyo-night | catppuccin | nord | gruvbox | everforest | light

Targets:
  omarchy | kde | gnome | wayland | macos | windows | embedded
EOF
}

if [[ $# -lt 1 ]]; then
    usage
    exit 1
fi

SUBCMD="$1"
shift

case "$SUBCMD" in
    build)
        cmd_build "$@"
        ;;
    test)
        cmd_test "$@"
        ;;
    run)
        cmd_run "$@"
        ;;
    screenshot)
        cmd_screenshot "$@"
        ;;
    -h|--help|help)
        usage
        ;;
    *)
        echo "Unknown command: $SUBCMD" >&2
        usage >&2
        exit 1
        ;;
esac
