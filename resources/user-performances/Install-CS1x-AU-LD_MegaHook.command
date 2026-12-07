#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
COMPONENT_SOURCE="$SCRIPT_DIR/CS1x.component"
PERFORMANCE_SOURCE="$SCRIPT_DIR/LD_MegaHook.SYX"
VOICE_REFERENCE_SOURCE="$SCRIPT_DIR/044_LD_MegaHook.voice-reference.csv"
PRESET_BANK_SOURCE="$SCRIPT_DIR/CS1x_Factory_Preset_Bank.bank"
PRESET_REFERENCE_SOURCE="$SCRIPT_DIR/CS1x_Factory_Preset_Bank.reference.csv"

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
if [[ ! -s "$PRESET_BANK_SOURCE" || ! -s "$PRESET_REFERENCE_SOURCE" ]]; then
  echo "The verified factory Preset bank/reference CSV is missing beside this installer."
  exit 1
fi
PRESET_BANK_SIZE="$(/usr/bin/stat -f%z "$PRESET_BANK_SOURCE")"
PRESET_BANK_SHA="$(/usr/bin/shasum -a 256 "$PRESET_BANK_SOURCE" | /usr/bin/awk '{print $1}')"
if [[ "$PRESET_BANK_SIZE" != "40576" || "$PRESET_BANK_SHA" != "ebbe08e7ad5efac5bead4e9179e033cfd3df7502eecb352c031c8f00b0b96600" ]]; then
  echo "Factory Preset bank validation failed (size=$PRESET_BANK_SIZE SHA-256=$PRESET_BANK_SHA)."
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

PRESET_BANK_DEST="$PERFORMANCE_DIR/00_CS1x_Factory_Preset_Bank.bank"
if [[ -e "$PRESET_BANK_DEST" ]] && ! /usr/bin/cmp -s "$PRESET_BANK_SOURCE" "$PRESET_BANK_DEST"; then
  mv "$PRESET_BANK_DEST" "$PRESET_BANK_DEST.backup.$(date +%Y%m%d-%H%M%S)"
fi
/usr/bin/ditto "$PRESET_BANK_SOURCE" "$PRESET_BANK_DEST"
/usr/bin/ditto "$PRESET_REFERENCE_SOURCE" "$PERFORMANCE_DIR/CS1x_Factory_Preset_Bank.reference.csv"

RUNTIME_MANIFEST="$HOME/Library/Application Support/Yamaha CS1x/RuntimeBundle/runtime.ini"
if [[ ! -s "$RUNTIME_MANIFEST" ]]; then
  echo "WARNING: no RuntimeBundle found at:"
  echo "  $RUNTIME_MANIFEST"
  echo "Install a valid RuntimeBundle before expecting the AU Performance engine to activate."
fi

echo
echo "Installed CS1x Audio Unit:"
echo "  $COMPONENT_DEST"
echo "Installed factory Preset bank (128 slots):"
echo "  $PRESET_BANK_DEST"
echo "Installed User Performance:"
echo "  $PERFORMANCE_DEST"
echo "Installed verified voice reference:"
echo "  $PERFORMANCE_DIR/044_LD_MegaHook.voice-reference.csv"
echo
echo "Restart Logic Pro, then open Plug-in Manager and use Reset & Rescan Selection for XYTF: Yamaha CS1x AU Lab."
echo "The 128 factory Performances and LD_MegaHook will be selectable. Some entries are still marked AWM2 MAP MISSING until verified factory voice/sample zones are added."
