#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
COMPONENT_SOURCE="$SCRIPT_DIR/CS1x.component"
PERFORMANCE_SOURCE="$SCRIPT_DIR/LD_MegaHook.SYX"
VOICE_REFERENCE_SOURCE="$SCRIPT_DIR/044_LD_MegaHook.voice-reference.csv"

if [[ ! -d "$COMPONENT_SOURCE" ]]; then
  echo "CS1x.component is missing beside this installer."
  exit 1
fi
if [[ ! -s "$PERFORMANCE_SOURCE" ]]; then
  echo "LD_MegaHook.SYX is missing or empty beside this installer."
  exit 1
fi
if [[ ! -s "$VOICE_REFERENCE_SOURCE" ]]; then
  echo "The MegaHook voice-reference CSV is missing beside this installer."
  exit 1
fi

COMPONENT_DIR="$HOME/Library/Audio/Plug-Ins/Components"
COMPONENT_DEST="$COMPONENT_DIR/CS1x.component"
mkdir -p "$COMPONENT_DIR"

if [[ -e "$COMPONENT_DEST" ]]; then
  BACKUP="$COMPONENT_DEST.backup.$(date +%Y%m%d-%H%M%S)"
  mv "$COMPONENT_DEST" "$BACKUP"
  echo "Previous AU backed up to: $BACKUP"
fi
/usr/bin/ditto "$COMPONENT_SOURCE" "$COMPONENT_DEST"

PERFORMANCE_DIR="$HOME/Library/Application Support/Yamaha CS1x/Performances"
PERFORMANCE_DEST="$PERFORMANCE_DIR/04_LD_MegaHook.SYX"
mkdir -p "$PERFORMANCE_DIR"
if [[ -e "$PERFORMANCE_DEST" ]] && ! /usr/bin/cmp -s "$PERFORMANCE_SOURCE" "$PERFORMANCE_DEST"; then
  mv "$PERFORMANCE_DEST" "$PERFORMANCE_DEST.backup.$(date +%Y%m%d-%H%M%S)"
fi
/usr/bin/ditto "$PERFORMANCE_SOURCE" "$PERFORMANCE_DEST"
/usr/bin/ditto "$VOICE_REFERENCE_SOURCE" "$PERFORMANCE_DIR/044_LD_MegaHook.voice-reference.csv"

RUNTIME_MANIFEST="$HOME/Library/Application Support/Yamaha CS1x/RuntimeBundle/runtime.ini"
if [[ ! -s "$RUNTIME_MANIFEST" ]]; then
  echo "WARNING: no RuntimeBundle found at:"
  echo "  $RUNTIME_MANIFEST"
  echo "Install a valid RuntimeBundle before expecting the AU Performance engine to activate."
fi

echo
echo "Installed CS1x Audio Unit:"
echo "  $COMPONENT_DEST"
echo "Installed User Performance:"
echo "  $PERFORMANCE_DEST"
echo "Installed verified voice reference:"
echo "  $PERFORMANCE_DIR/044_LD_MegaHook.voice-reference.csv"
echo
echo "Restart Logic Pro, then open Plug-in Manager and use Reset & Rescan Selection for XYTF: Yamaha CS1x AU Lab."
echo "LD_MegaHook will be selectable. Its current AWM2 sample/voice map is not yet available, so it loads Performance parameters but will not sound until mapped."
