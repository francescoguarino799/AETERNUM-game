#!/usr/bin/env bash
# Downloads the pinned Godot build into .godot-bin/ and verifies its SHA-512.
# Linux x86_64 only (used by CI). Windows: tools/setup_godot.ps1.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(tr -d '[:space:]' < "$ROOT/tools/godot_version.txt")"
ASSET="Godot_v${VERSION}_linux.x86_64.zip"
BASE="https://github.com/godotengine/godot/releases/download/${VERSION}"
DEST="$ROOT/.godot-bin"

mkdir -p "$DEST"
cd "$DEST"
if [ -x "Godot_v${VERSION}_linux.x86_64" ]; then
  echo "Godot ${VERSION} already present."
  exit 0
fi
curl -fsSL -o "$ASSET" "$BASE/$ASSET"
curl -fsSL -o SHA512-SUMS.txt "$BASE/SHA512-SUMS.txt"
grep " ${ASSET}\$" SHA512-SUMS.txt | sha512sum -c -
unzip -q -o "$ASSET"
rm "$ASSET"
chmod +x "Godot_v${VERSION}_linux.x86_64"
echo "Installed $DEST/Godot_v${VERSION}_linux.x86_64"
