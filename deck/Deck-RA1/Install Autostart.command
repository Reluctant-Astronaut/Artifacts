#!/bin/bash
# Deck RA-1: start the bridge by itself whenever you log in to this Mac, in the background, with no window.
# Run it again after unzipping a newer Deck to move the autostart to the new folder. Keep this folder where it is.
DIR="$(cd "$(dirname "$0")" && pwd)"
xattr -dr com.apple.quarantine "$DIR" 2>/dev/null
clear
echo "Setting up the Deck bridge to start by itself..."
"$DIR/bridge/autostart.sh" install || { read -n 1 -s -r -p "Something went wrong. Press any key to close."; exit 1; }
"$DIR/bridge/autostart.sh" show
echo
echo "  Done. The Deck bridge now runs in the background and starts by itself when you log in."
echo "  You can close this window. To see the address again later, double-click Start Deck.command."
echo "  To turn the autostart off: Remove Autostart.command."
echo
read -n 1 -s -r -p "Press any key to close."
