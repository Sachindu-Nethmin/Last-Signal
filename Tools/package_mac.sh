#!/bin/bash
# Package Out_of_Range as a macOS Development build.
# Override UNREAL_ENGINE_DIR if your engine lives somewhere else.
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
ENGINE_DIR="${UNREAL_ENGINE_DIR:-/Users/Shared/Epic Games/UE_5.8/Engine}"
PROJECT_FILE="$PROJECT_DIR/Out_of_Range.uproject"
ARCHIVE_DIR="${1:-$PROJECT_DIR/Packaged/Mac}"

if [ ! -f "$ENGINE_DIR/Build/BatchFiles/RunUAT.sh" ]; then
  echo "Unreal Engine not found at: $ENGINE_DIR" >&2
  echo "Set UNREAL_ENGINE_DIR to your UE 5.8 Engine folder." >&2
  exit 1
fi

mkdir -p "$ARCHIVE_DIR"

# macOS refuses to codesign bundles that carry Finder/resource-fork xattrs.
# These build folders get regenerated, so clear their xattrs before each run.
xattr -cr "$PROJECT_DIR/Binaries" "$PROJECT_DIR/Intermediate" "$PROJECT_DIR/Build" 2>/dev/null || true

"$ENGINE_DIR/Build/BatchFiles/RunUAT.sh" BuildCookRun \
  -project="$PROJECT_FILE" \
  -noP4 \
  -platform=Mac \
  -clientconfig=Development \
  -serverconfig=Development \
  -build \
  -cook \
  ${COOK_MAPS:--allmaps} \
  -stage \
  -pak \
  -package \
  -archive \
  -archivedirectory="$ARCHIVE_DIR" \
  -utf8output \
  -unattended

echo
echo "Mac build archived to: $ARCHIVE_DIR"
find "$ARCHIVE_DIR" -maxdepth 2 -name "*.app" -print
