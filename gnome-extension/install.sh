#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Installs and enables the Beyco GNOME Shell Wallpaper Bridge extension for the current user.

set -euo pipefail

UUID="beyco-desktop-bridge@beycan.net"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="${SCRIPT_DIR}/${UUID}"
DEST_DIR="${HOME}/.local/share/gnome-shell/extensions/${UUID}"

mkdir -p "${HOME}/.local/share/gnome-shell/extensions"
rm -rf "${DEST_DIR}"
cp -r "${SRC_DIR}" "${DEST_DIR}"

echo "Installed ${UUID} -> ${DEST_DIR}"

if command -v gnome-extensions >/dev/null 2>&1; then
    if gnome-extensions enable "${UUID}" 2>/dev/null; then
        echo "Enabled ${UUID}."
    else
        echo "Note: GNOME Shell needs a fresh session (log out and log back in) before enabling a newly installed extension on Wayland."
        echo "After logging back in, run: gnome-extensions enable ${UUID}"
    fi
fi
