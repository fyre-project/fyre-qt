#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FYRE_TCK_DIR="${FYRE_TCK_DIR:-${ROOT_DIR}/../fyre-tck}"
export FYRE_TCK_DIR

if [[ ! -d "${FYRE_TCK_DIR}/fixtures" ]]; then
    echo "ERROR: FYRE_TCK_DIR fixtures not found at ${FYRE_TCK_DIR}/fixtures" >&2
    exit 1
fi

BUILD_DIR="${FYRE_QT_TCK_BUILD_DIR:-${ROOT_DIR}/build}"
TEST_BIN="${BUILD_DIR}/fyre_qt_tck_test"

if [[ ! -x "${TEST_BIN}" ]]; then
    cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON >/dev/null
    cmake --build "${BUILD_DIR}" --target fyre_qt_tck_test -j >/dev/null
fi

QT_QPA_PLATFORM=offscreen "${TEST_BIN}"
