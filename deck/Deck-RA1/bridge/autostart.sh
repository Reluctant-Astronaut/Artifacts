#!/bin/bash
# Deck RA-1 autostart: the bridge as a background service of your Mac user (a LaunchAgent).
# It starts when you log in, runs with no window, and macOS restarts it if it ever stops.
#   autostart.sh install     set it up (or move it to this copy of the Deck folder) and start it now
#   autostart.sh uninstall   remove it
#   autostart.sh installed   exit 0 if it is set up
#   autostart.sh show        print the address and QR code of the running bridge
LABEL="com.reluctantastronaut.deck-ra1"
PLIST="$HOME/Library/LaunchAgents/$LABEL.plist"
LOG="$HOME/Library/Logs/Deck RA-1.log"
DIR="$(cd "$(dirname "$0")/.." && pwd)"
DOMAIN="gui/$(id -u)"

findNode() {
  local n="$DIR/bridge/runtime/node"
  if [ "$(uname -m)" != "arm64" ] || [ ! -x "$n" ]; then
    n="$(command -v node || ls /opt/homebrew/bin/node /usr/local/bin/node 2>/dev/null | head -n 1)"
  fi
  echo "$n"
}
esc() { printf '%s' "$1" | sed -e 's/&/\&amp;/g' -e 's/</\&lt;/g' -e 's/>/\&gt;/g'; }

stopOtherBridges() {   # a bridge started by hand from any copy of the folder
  for pid in $(lsof -nP -tiTCP:${DECK_PORT:-8080} -sTCP:LISTEN 2>/dev/null); do
    ps -o command= -p "$pid" | grep -q "server.js" && kill "$pid" 2>/dev/null
  done
  sleep 1
}

show() {
  for i in 1 2 3 4 5 6 7 8 9 10; do
    grep -q "Leave this window open" "$LOG" 2>/dev/null && break
    sleep 1
  done
  # the newest start-up message: the address, and the QR code for the iPad or iPhone
  awk '/Reluctant Astronaut · Deck RA-1/{buf=""} {buf=buf $0 "\n"} END{printf "%s", buf}' "$LOG" 2>/dev/null \
    | grep -v "Leave this window open\|Ctrl+C"
}

case "$1" in
  install)
    NODE="$(findNode)"
    [ -z "$NODE" ] && { echo "Node.js was not found."; exit 1; }
    xattr -dr com.apple.quarantine "$DIR" 2>/dev/null
    mkdir -p "$HOME/Library/LaunchAgents" "$(dirname "$LOG")"
    launchctl bootout "$DOMAIN/$LABEL" 2>/dev/null
    stopOtherBridges
    cat > "$PLIST" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key><string>$LABEL</string>
    <key>ProgramArguments</key>
    <array>
        <string>$(esc "$NODE")</string>
        <string>$(esc "$DIR/bridge/server.js")</string>
    </array>
    <key>WorkingDirectory</key><string>$(esc "$DIR/bridge")</string>
    <key>RunAtLoad</key><true/>
    <key>KeepAlive</key><true/>
    <key>ThrottleInterval</key><integer>5</integer>
    <key>ProcessType</key><string>Interactive</string>
    <key>StandardOutPath</key><string>$(esc "$LOG")</string>
    <key>StandardErrorPath</key><string>$(esc "$LOG")</string>
</dict>
</plist>
PL
    : > "$LOG"
    launchctl bootstrap "$DOMAIN" "$PLIST" 2>/dev/null || launchctl load -w "$PLIST"
    launchctl kickstart -k "$DOMAIN/$LABEL" 2>/dev/null
    ;;
  uninstall)
    launchctl bootout "$DOMAIN/$LABEL" 2>/dev/null || launchctl unload -w "$PLIST" 2>/dev/null
    rm -f "$PLIST"
    ;;
  installed) [ -f "$PLIST" ] ;;
  show) show ;;
  *) echo "usage: autostart.sh install|uninstall|installed|show"; exit 2 ;;
esac
