#!/bin/sh
# Mixxed-er installer for Macs with Apple silicon.
#
#   curl -fsSL https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/install.sh | sh
#
# Downloads the latest release, checks it, puts it in Applications and opens it.
# Optional: MIXXED_ER_DIR=<folder> installs somewhere else,
#           MIXXED_ER_NO_OPEN=1 does not open the app afterwards.
set -eu

URL="${MIXXED_ER_URL:-https://github.com/lucabrbi/mixxed-er/releases/latest/download/Mixxed-er.tar.xz}"
APP="Mixxed-er.app"

say() { printf '%s\n' "$*"; }
fail() { printf 'Mixxed-er: %s\n' "$*" >&2; exit 1; }

main() {
    [ "$(uname -s)" = "Darwin" ] || fail "this is a Mac app."
    [ "$(sysctl -n hw.optional.arm64 2>/dev/null || echo 0)" = "1" ] ||
        fail "this build needs a Mac with Apple silicon (M1 or newer)."
    [ "$(sw_vers -productVersion | cut -d. -f1)" -ge 11 ] ||
        fail "this build needs macOS 11 or newer."

    dir="${MIXXED_ER_DIR:-/Applications}"
    if [ ! -w "$dir" ]; then
        dir="$HOME/Applications"
        mkdir -p "$dir"
    fi
    if [ -e "$dir/$APP" ] && pgrep -x Mixxed-er >/dev/null 2>&1; then
        fail "the app is open. Quit it first, then run this again."
    fi

    # Next to the destination, so that the final step is a plain rename.
    work="$(mktemp -d "$dir/.mixxed-er.XXXXXX")"
    trap 'rm -rf "${work:?}"' EXIT
    trap 'exit 1' INT TERM

    say "Downloading Mixxed-er..."
    curl -fL --progress-bar --retry 3 -o "$work/app.tar.xz" "$URL" ||
        fail "the download failed."
    mkdir "$work/new"
    tar -xJf "$work/app.tar.xz" -C "$work/new" || fail "the download is damaged."
    codesign --verify --deep --strict "$work/new/$APP" 2>/dev/null ||
        fail "the download is damaged."

    if [ -e "$dir/$APP" ]; then
        mv "$dir/$APP" "$work/old.app"
    fi
    if ! mv "$work/new/$APP" "$dir/$APP"; then
        [ ! -e "$work/old.app" ] || mv "$work/old.app" "$dir/$APP"
        fail "could not write to $dir."
    fi

    say "Installed in $dir."
    [ -n "${MIXXED_ER_NO_OPEN:-}" ] || open "$dir/$APP"
}

main "$@"
