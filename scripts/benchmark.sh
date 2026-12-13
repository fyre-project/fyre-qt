#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build-release"

echo "=== [1/5] Configuring Release build (${BUILD_DIR}) ==="
cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release

echo "=== [2/5] Building Release targets (checking for 0 warnings) ==="
BUILD_LOG="$(mktemp)"
trap 'rm -f "${BUILD_LOG}"' EXIT
cmake --build "${BUILD_DIR}" -j 2>&1 | tee "${BUILD_LOG}"

if grep -E "warning:" "${BUILD_LOG}" >/dev/null 2>&1; then
    echo "FAIL: Compiler/linker warnings detected in Release build!"
    exit 1
fi
echo "PASS: Release build completed with 0 warnings."

echo "=== [3/5] Running Release ctest suite ==="
QT_QPA_PLATFORM=offscreen ctest --test-dir "${BUILD_DIR}" --output-on-failure

echo "=== [4/5] Running 200-op RenderCommit burst telemetry ==="
QT_QPA_PLATFORM=offscreen "${BUILD_DIR}/libs/fyre-showcase-kit/fyre_showcase_tests" testBenchmark200OpBurst

echo "=== [5/5] Auditing Release linkage & debug-symbol stripping ==="
APP_BIN="${BUILD_DIR}/app/FyreQtShowcase"
CORE_LIB="${BUILD_DIR}/libs/fyre-qt/libfyre_qt.a"

if [[ ! -x "${APP_BIN}" ]]; then
    echo "FAIL: Release binary not found at ${APP_BIN}"
    exit 1
fi

FORBIDDEN_LIBS="QtPositioning|QtSensors|QtDBus|CoreLocation|CoreMotion|UserNotifications"
if command -v otool >/dev/null 2>&1; then
    LINK_OUT="$(otool -L "${APP_BIN}")"
elif command -v ldd >/dev/null 2>&1; then
    LINK_OUT="$(ldd "${APP_BIN}")"
else
    echo "FAIL: Neither otool nor ldd is available to audit linkage."
    exit 1
fi

if echo "${LINK_OUT}" | grep -E "${FORBIDDEN_LIBS}" >/dev/null 2>&1; then
    echo "FAIL: Core FyreQtShowcase links forbidden opt-in/privacy library:"
    echo "${LINK_OUT}" | grep -E "${FORBIDDEN_LIBS}"
    exit 1
fi
echo "PASS: Core FyreQtShowcase has zero privacy/sensor/DBus library linkage."

FORBIDDEN_DX_SYMBOLS="FyreDiagnosticsOverlay|FyreNodeHighlightOverlay|diagnosticsHudVisible|setDiagnosticsHudVisible|highlightedNodeId|setHighlightedNode|clearHighlightedNode|diagnosticsOverlaySnapshot"
if nm -gU "${APP_BIN}" 2>/dev/null | grep -E "${FORBIDDEN_DX_SYMBOLS}" >/dev/null 2>&1 \
   || nm "${CORE_LIB}" 2>/dev/null | grep -E "${FORBIDDEN_DX_SYMBOLS}" >/dev/null 2>&1; then
    echo "FAIL: Release build contains stripped debug-only DX overlay symbols!"
    nm "${CORE_LIB}" 2>/dev/null | grep -E "${FORBIDDEN_DX_SYMBOLS}" || true
    exit 1
fi
echo "PASS: Release binaries contain 0 debug-only DX overlay symbols."

echo "=== ALL RELEASE BENCHMARK & AUDIT CHECKS PASSED ==="
