#!/bin/zsh
# Build a self-contained, double-click macOS app for a game: the game, the native runtime (port-runner +
# dxil-metald), saves, settings and caches all live inside the .app.
# Usage: tools/macapp/build_app.sh <game_dir> <exe_name> [app_name] [out_dir]
# The original game folder is only read. Rebuilding refreshes the runtime and the game files; saves, settings
# and caches already inside the app are kept.
set -e
ROOT="${0:A:h:h:h}"
. "$ROOT/tools/env.sh"
GAME="${1:A}"; EXE="$2"; NAME="${3:-${GAME:t}}"; OUTDIR="${4:-$ROOT/dist}"
[ -f "$GAME/$EXE" ] || { echo "no $EXE in $GAME"; exit 1; }
APP="$OUTDIR/$NAME.app"; C="$APP/Contents"
GAME_ID=$(echo "${GAME:t}" | tr -c 'A-Za-z0-9\n' '_')
GDIR="$IZZ_DEV/build/games/$GAME_ID"   # izz run's per-game state (caches, virtual C:)
TMP="$IZZ_DEV/build/tmp/izz-app.$$"; mkdir -p "$TMP"
mkdir -p "$C/MacOS" "$C/Resources/game" "$C/Resources/data"

echo "runtime…"
clang -arch arm64 -O2 -mmacosx-version-min=26.0 "$ROOT/tools/macapp/launcher.c" -o "$C/MacOS/launcher"
cp -f "$CARGO_TARGET_DIR/release/port-runner" "$CARGO_TARGET_DIR/release/dxil-metald" "$C/MacOS/"
echo "$EXE" > "$C/Resources/launch.conf"
if [ -n "$(find "$GAME" -iname 'steam_api*.dll' ! -name '._*' -print -quit)" ]; then echo steam >> "$C/Resources/launch.conf"; fi

echo "icon…"
if "$IZZ_DEV/venv/bin/python" -I "$ROOT/tools/macapp/pe_icon.py" "$GAME/$EXE" "$TMP/game.ico" >/dev/null 2>&1; then
sips -s format png "$TMP/game.ico" --out "$TMP/game.png" >/dev/null
mkdir -p "$TMP/icon.iconset"
for s in 16 32 128 256 512; do
  sips -z $s $s "$TMP/game.png" --out "$TMP/icon.iconset/icon_${s}x${s}.png" >/dev/null
  sips -z $((s*2)) $((s*2)) "$TMP/game.png" --out "$TMP/icon.iconset/icon_${s}x${s}@2x.png" >/dev/null
done
iconutil -c icns "$TMP/icon.iconset" -o "$C/Resources/AppIcon.icns"
else echo "  no icon in $EXE, using the default one"; fi

ID="com.izzatscripts.$(echo "$NAME" | tr -cd 'A-Za-z0-9' | head -c 40)"
cat > "$C/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>$NAME</string>
  <key>CFBundleDisplayName</key><string>$NAME</string>
  <key>CFBundleIdentifier</key><string>$ID</string>
  <key>CFBundleExecutable</key><string>launcher</string>
  <key>CFBundleIconFile</key><string>AppIcon</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>1.0</string>
  <key>LSMinimumSystemVersion</key><string>26.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>LSApplicationCategoryType</key><string>public.app-category.action-games</string>
</dict></plist>
PLIST

echo "game files (first build copies everything; later builds only what changed)…"
rsync -a --delete --exclude '._*' --exclude '/SaveData/' --exclude '/config.ini' "$GAME/" "$C/Resources/game/"
# Saves and settings: seeded from beside the original game on the first build only.
if [ ! -d "$C/Resources/game/SaveData" ] && [ -d "$GAME/SaveData" ]; then
  rsync -a --exclude '._*' "$GAME/SaveData/" "$C/Resources/game/SaveData/"
fi
if [ ! -f "$C/Resources/game/config.ini" ]; then
  if [ -f "$GAME/SaveData/Graphics.ini" ]; then
    grep -v '^[[:space:]]*;' "$GAME/SaveData/Graphics.ini" | sed 's/$/\r/' > "$C/Resources/game/config.ini"
  elif [ -f "$GAME/config.ini" ]; then cp "$GAME/config.ini" "$C/Resources/game/config.ini"; fi
fi
echo "caches…"
for d in cache drive_c; do
  [ -d "$GDIR/$d" ] && [ ! -d "$C/Resources/data/$d" ] && rsync -a --exclude '._*' "$GDIR/$d/" "$C/Resources/data/$d/"
done
find "$APP" -name '._*' -delete 2>/dev/null || true
rm -rf "$TMP"
du -sh "$APP" | cut -f1 | sed 's/^/size: /'
echo "built: $APP"
