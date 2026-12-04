#!/bin/bash
# Deck RA-1: stop starting the bridge by itself. (Start Deck.command still works by hand.)
DIR="$(cd "$(dirname "$0")" && pwd)"
"$DIR/bridge/autostart.sh" uninstall
echo "The Deck bridge no longer starts by itself, and has been stopped."
read -n 1 -s -r -p "Press any key to close."
