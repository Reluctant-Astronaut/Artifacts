#!/bin/bash
# Deck RA-1: double-click to start the bridge between the iPad / iPhone and Cubase. Keep this window open while you work
# (or use Install Autostart.command once, and the bridge runs by itself in the background).
# Start it before Cubase. Everything it needs is in this folder (its own copy of Node.js included).
DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR/bridge" || exit 1
clear
# Files downloaded from the internet are quarantined by macOS; lift that for this folder only (the first run needs it)
xattr -dr com.apple.quarantine "$DIR" 2>/dev/null
NODE="$DIR/bridge/runtime/node"
if [ "$(uname -m)" != "arm64" ] || [ ! -x "$NODE" ]; then
  NODE="$(command -v node || ls /opt/homebrew/bin/node /usr/local/bin/node 2>/dev/null | head -n 1)"
fi
if [ -z "$NODE" ]; then
  echo "Node.js was not found. This Mac needs either Apple Silicon (the bundled copy) or Node.js from https://nodejs.org."
  read -n 1 -s -r -p "Press any key to close."; exit 1
fi
# Autostart set up? Then the bridge already runs in the background: make sure it runs from this copy of the folder
# (so a newer Deck takes over), restart it, and show its address.
if "$DIR/bridge/autostart.sh" installed; then
  echo "The Deck bridge runs in the background (autostart). Restarting it from this folder..."
  "$DIR/bridge/autostart.sh" install && "$DIR/bridge/autostart.sh" show
  echo; echo "  You can close this window: the bridge keeps running."
  read -n 1 -s -r -p "Press any key to close."; exit 0
fi
# A bridge already running (perhaps from an older copy of this folder)? Stop it, so this one, and its panel, is the one served.
for pid in $(lsof -nP -tiTCP:${DECK_PORT:-8080} -sTCP:LISTEN 2>/dev/null); do
  if ps -o command= -p "$pid" | grep -q "server.js"; then
    echo "Stopping the Deck bridge that was already running (it may be an older version)..."
    kill "$pid" 2>/dev/null; sleep 1
  else
    echo "Port ${DECK_PORT:-8080} is in use by another program. Close it, or start with DECK_PORT=9000."
    read -n 1 -s -r -p "Press any key to close."; exit 1
  fi
done
"$NODE" server.js
echo
read -n 1 -s -r -p "The bridge stopped. Press any key to close."
