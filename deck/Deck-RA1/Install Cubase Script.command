#!/bin/bash
# Deck RA-1: copies the MIDI Remote script into Cubase's user script folder.
DIR="$(cd "$(dirname "$0")" && pwd)"
xattr -dr com.apple.quarantine "$DIR" 2>/dev/null
SRC="$DIR/cubase/ReluctantAstronaut"
DEST="$HOME/Documents/Steinberg/Cubase/MIDI Remote/Driver Scripts/Local"
mkdir -p "$DEST" && cp -R "$SRC" "$DEST/" \
  && echo "Installed: $DEST/ReluctantAstronaut/DeckRA1" \
  && echo && echo "Next: start the Deck (Start Deck.command), then open Cubase. If Cubase is already open:" \
  && echo "Lower Zone > MIDI Remote > Reload Scripts."
echo
read -n 1 -s -r -p "Press any key to close."
