#!/bin/sh
set -eu

if [ "$#" -ne 1 ]; then
    echo "Usage: $0 <path-to-KieselIntegrity>"
    exit 2
fi

if [ -z "${HOME:-}" ]; then
    echo "ERROR: HOME is not set."
    exit 1
fi

PROJECT_ROOT=$(CDPATH= cd "$(dirname "$0")/.." && pwd)
VERIFIER=$1

case "$VERIFIER" in
    /*) ;;
    *) VERIFIER="$PWD/$VERIFIER" ;;
esac

if [ ! -x "$VERIFIER" ]; then
    echo "ERROR: KieselIntegrity executable not found:"
    echo "$VERIFIER"
    exit 1
fi

MANIFEST_DIR="$HOME/KieselIDE-security"
MANIFEST="$MANIFEST_DIR/manifest.kim"
LOCK_DIR="$MANIFEST_DIR/.enrollment.lock"
STATE_DIR="$HOME/.config/KieselIDE"
STATE_MARKER="$STATE_DIR/integrity-enrolled"

mkdir -p "$MANIFEST_DIR" "$STATE_DIR"

manifest_exists() {
    [ -e "$MANIFEST" ] || [ -L "$MANIFEST" ]
}

manifest_valid() {
    [ -f "$MANIFEST" ] && [ -s "$MANIFEST" ]
}

write_marker() {
    MARKER_TEMP="$STATE_DIR/integrity-enrolled.tmp.$$"
    printf '%s\n' "KieselIDE integrity enrollment completed." > "$MARKER_TEMP"
    mv "$MARKER_TEMP" "$STATE_MARKER"
}

if [ -e "$STATE_MARKER" ] && ! manifest_valid; then
    echo "ERROR: Integrity manifest is missing or invalid after enrollment."
    echo "Refusing automatic re-enrollment."
    echo "Expected manifest: $MANIFEST"
    exit 1
fi

if manifest_exists; then
    if ! manifest_valid; then
        echo "ERROR: Existing integrity manifest is not a valid non-empty regular file."
        exit 1
    fi

    if [ ! -e "$STATE_MARKER" ]; then
        write_marker
        echo "Existing manifest recognized; enrollment state established."
    else
        echo "Integrity manifest already exists; preserving existing baseline."
    fi
    exit 0
fi

if ! mkdir "$LOCK_DIR" 2>/dev/null; then
    attempts=0
    while [ "$attempts" -lt 30 ]; do
        if [ -e "$STATE_MARKER" ] && ! manifest_valid; then
            echo "ERROR: Integrity manifest is missing or invalid after enrollment."
            exit 1
        fi

        if manifest_valid; then
            echo "Integrity manifest was enrolled by another build."
            exit 0
        fi

        sleep 1
        attempts=$((attempts + 1))
    done

    echo "ERROR: Another integrity enrollment may be running."
    exit 1
fi

TEMP_MANIFEST="$MANIFEST_DIR/manifest.kim.tmp.$$"
MARKER_TEMP="$STATE_DIR/integrity-enrolled.tmp.$$"

cleanup() {
    rm -f "$TEMP_MANIFEST" "$MARKER_TEMP"
    rmdir "$LOCK_DIR" 2>/dev/null || true
}

trap cleanup EXIT HUP INT TERM

if [ -e "$STATE_MARKER" ] && ! manifest_valid; then
    echo "ERROR: Integrity manifest is missing or invalid after enrollment."
    exit 1
fi

if manifest_exists; then
    if ! manifest_valid; then
        echo "ERROR: Existing integrity manifest is invalid."
        exit 1
    fi
    echo "Integrity manifest already exists; preserving existing baseline."
    exit 0
fi

echo "Project root: $PROJECT_ROOT"
echo "Manifest:     $MANIFEST"

"$VERIFIER" generate "$PROJECT_ROOT" "$TEMP_MANIFEST"

if [ ! -s "$TEMP_MANIFEST" ]; then
    echo "ERROR: Manifest generation produced no usable file."
    exit 1
fi

mv "$TEMP_MANIFEST" "$MANIFEST"

printf '%s\n' "KieselIDE integrity enrollment completed." > "$MARKER_TEMP"
mv "$MARKER_TEMP" "$STATE_MARKER"

echo "Integrity enrollment completed."
echo "Enrollment state recorded."
