#!/bin/sh
# install.sh: install (or update) the Monorax extension in VSCodium and
# VS Code.
#
#   editors/vscode/install.sh [option for the editor ...]
#
# Packs this folder into build/monorax.vsix and gives it to every editor
# found, with the editor's own --install-extension. Run it again after
# changing the extension, then reload the window. Needs python3.

set -eu

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
vsix="$root/build/monorax.vsix"
mkdir -p "$root/build"

# A .vsix is a zip file with the extension in its extension/ folder.
python3 - "$here" "$vsix" <<'PYTHON'
import os, sys, zipfile
here, vsix = sys.argv[1:]
types = "".join('<Default Extension="%s" ContentType="%s"/>' % t for t in [
    ("json", "application/json"), ("js", "application/javascript"),
    ("svg", "image/svg+xml"), ("md", "text/markdown")])
with zipfile.ZipFile(vsix, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("[Content_Types].xml", '<?xml version="1.0" encoding="utf-8"?>'
               '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
               + types + '</Types>')
    for name in ["package.json", "extension.js", "language-configuration.json",
                 "README.md", "icons/monorax.svg", "syntaxes/monorax.tmLanguage.json"]:
        z.write(os.path.join(here, name), "extension/" + name)
PYTHON

found=0
install() {     # install <editor's name> <command ...>
    name="$1"
    shift
    echo "$name:"
    "$@" --install-extension "$vsix" --force
    found=1
}

app=/app/share/codium
if [ "${FLATPAK_ID:-}" = com.vscodium.codium ] && [ -f "$app/resources/app/out/cli.js" ]; then
    # The terminal inside the Flatpak VSCodium, which has no codium command.
    # The extensions folder is the one its launcher gives it.
    install "VSCodium (Flatpak)" env ELECTRON_RUN_AS_NODE=1 \
        "$app/com.vscodium.codium" "$app/resources/app/out/cli.js" \
        --extensions-dir "$XDG_DATA_HOME/codium/extensions" "$@"
else
    if command -v flatpak > /dev/null && flatpak info com.vscodium.codium > /dev/null 2>&1; then
        install "VSCodium (Flatpak)" flatpak run com.vscodium.codium "$@"
    fi
    if command -v codium > /dev/null; then install "VSCodium" codium "$@"; fi
    if command -v code > /dev/null; then install "VS Code" code "$@"; fi
fi

if [ "$found" = 0 ]; then
    echo "install.sh: no VSCodium or VS Code found. In the editor, use" >&2
    echo "\"Extensions: Install from VSIX...\" and choose $vsix" >&2
    exit 1
fi
echo "Now reload the window: Ctrl+Shift+P, Developer: Reload Window."
