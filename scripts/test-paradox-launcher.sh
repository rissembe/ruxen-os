#!/bin/bash
# Test : lance le lanceur Paradox dans le préfixe Wine de GameHub, GPU Chromium désactivé.
# À lancer depuis un Terminal graphique (macdrv a besoin de la session Aqua).
# Usage : test-paradox-launcher.sh [options Chromium...]   (défaut : --disable-gpu)
set -u
BASE="$HOME/Library/Application Support/com.gamemac.www/wine-engine"
W="$BASE/containers/wine_installations/10000073"
export WINEPREFIX="$BASE/containers/virtual_containers/6" WINEARCH=win64 WINEMSYNC=1
export WINEDEBUG=err+all,fixme-all LANG=fr_FR.UTF-8 PATH="$W/bin:/usr/bin:/bin"
export DYLD_FALLBACK_LIBRARY_PATH="$W/lib:$W/lib/wine/x86_64-unix"
export WINE_SONAME_LIBVULKAN="$W/lib/libMoltenVK.dylib" WINE_SONAME_LIBEGL="$W/lib/libEGL.1.dylib"
export WINE_NTDLL_SONAME="$W/lib/wine/x86_64-unix/ntdll.so" WINE_PATH="$W"
export WINEDLLPATH="$BASE/downloads/gptk-3.0-3/wine"
# GameHub fournit une partie du prefixe via une couche SandboxFS : il faut la meme injection.
M=$(ls -t "$WINEPREFIX"/.gamehub/layer-manifests/*.bin 2>/dev/null | head -1)
export DYLD_INSERT_LIBRARIES="/Applications/GameHub.app/Contents/Resources/libsandboxfs.dylib"
export SANDBOXFS_LIB_PATH="$DYLD_INSERT_LIBRARIES" SANDBOXFS_LAYER_MANIFEST="$M"
FLAGS=("$@"); [ ${#FLAGS[@]} -eq 0 ] && FLAGS=(--disable-gpu --disable-software-rasterizer)
LOG="${TMPDIR:-/tmp}/pdx-launcher-test.log"
echo "log: $LOG ; flags: ${FLAGS[*]}"
timeout 120 "$W/bin/wine" 'C:\Program Files\Paradox Interactive\launcher\launcher-v2.2024.15\Paradox Launcher.exe' "${FLAGS[@]}" \
  --pdxlGameDir 'C:\Program Files (x86)\Steam\steamapps\common\Cities Skylines II\Launcher' >"$LOG" 2>&1
echo "exit=$?"; grep -a -E "vkCreateBuffer|Cocoa|nodrv" "$LOG" | head
