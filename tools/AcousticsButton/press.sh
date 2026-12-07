#!/bin/bash
# The Acoustics Button: one press puts the newest Reluctant Astronaut Acoustics on this Mac.
#
#  1. waits if GitHub is still building a change, so the newest version is the one installed
#  2. downloads the plug-in (VST3 + AU), the Acoustics Measure app and the Hi-Fi sound device
#     from the "acoustics-latest" release (built on GitHub's Macs - no Xcode or Terminal needed here)
#  3. installs the plug-in in your own plug-in folders, the app in Applications
#  4. adds the "RA Acoustics Hi-Fi" sound device (for Tidal) - only the first time or when it changed;
#     macOS asks for your password for that one step
#  5. opens Acoustics Measure
#
# Room profiles (~/Library/Application Support/Reluctant Astronaut/Acoustics) are never touched.
# Reports to the button app with lines starting @status, @done or @error. Log: ~/Library/Logs/Acoustics Button.log
# Written for the bash 3.2 that ships with macOS.
set -u
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

REPO="${ACOUSTICS_REPO:-Reluctant-Astronaut/Artifacts}"
BRANCH="acoustics"
TAG="acoustics-latest"
LOG="$HOME/Library/Logs/Acoustics Button.log"
APPNAME="Acoustics Measure.app"
DRIVER="RAAcousticsHiFi.driver"
HAL="/Library/Audio/Plug-Ins/HAL"

mkdir -p "$(dirname "$LOG")"
log() { echo "$(date '+%Y-%m-%d %H:%M:%S')  $*" >> "$LOG"; }
status() { log "$1"; echo "@status $1"; }
fail() { log "FAILED: $1"; echo "@error $(echo "$1" | tr '\n' ' ' | tr -s ' ')"; exit 1; }
log "---- button pressed ($REPO)"

TMP="$(mktemp -d "${TMPDIR:-/tmp}/acoustics-button.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

# ---------------------------------------------------------------- 1. a build still running on GitHub?
waitForBuild() {
    local api="https://api.github.com/repos/$REPO/actions/runs?per_page=1&branch=$BRANCH" j="$TMP/run.json" st concl n=0
    while :; do
        curl -fsSL --connect-timeout 15 -H "Accept: application/vnd.github+json" -o "$j" "$api" 2>>"$LOG" || return 0
        st="$(plutil -extract workflow_runs.0.status raw -o - "$j" 2>/dev/null)"
        concl="$(plutil -extract workflow_runs.0.conclusion raw -o - "$j" 2>/dev/null)"
        [ -z "$st" ] && return 0
        if [ "$st" = "completed" ]; then
            [ "$concl" = "success" ] && return 0
            log "latest GitHub build: $concl"
            status "The newest GitHub build didn't succeed; installing the last good build."
            sleep 2
            return 0
        fi
        [ $n -ge 80 ] && fail "GitHub has been building for over 40 minutes. Press again later."
        status "GitHub is building the newest version… ($((n / 2)) min so far, usually 10–20)"
        sleep 30
        n=$((n + 1))
    done
}
status "Checking GitHub for the newest build…"
waitForBuild

# ---------------------------------------------------------------- 2. download
get() {
    curl -fsSL --retry 3 --connect-timeout 15 -o "$TMP/$1" "https://github.com/$REPO/releases/download/$TAG/$1" >> "$LOG" 2>&1
}
status "Downloading…"
get Acoustics-Plugin.zip || fail "Couldn't download from GitHub. Is the Mac online? If GitHub hasn't finished its first build yet, wait a few minutes and press again."
get Acoustics-Measure.zip || fail "Couldn't download the Acoustics Measure app. Press again to retry."
get Acoustics-HiFi-Device.zip || log "no Hi-Fi device in this build"
get build-info.txt || true
[ -f "$TMP/build-info.txt" ] && log "build: $(tr '\n' ' ' < "$TMP/build-info.txt")"

status "Checking the download…"
mkdir -p "$TMP/p" "$TMP/a" "$TMP/d"
ditto -x -k "$TMP/Acoustics-Plugin.zip" "$TMP/p" >> "$LOG" 2>&1 || fail "The download was damaged. Press again to retry."
ditto -x -k "$TMP/Acoustics-Measure.zip" "$TMP/a" >> "$LOG" 2>&1 || fail "The download was damaged. Press again to retry."
[ -f "$TMP/Acoustics-HiFi-Device.zip" ] && ditto -x -k "$TMP/Acoustics-HiFi-Device.zip" "$TMP/d" >> "$LOG" 2>&1
xattr -dr com.apple.quarantine "$TMP/p" "$TMP/a" "$TMP/d" 2>/dev/null || true
[ -d "$TMP/a/$APPNAME" ] || fail "The download didn't contain Acoustics Measure. Press again to retry."

# ---------------------------------------------------------------- 3. plug-in + app
status "Installing the plug-in…"
VST3="$HOME/Library/Audio/Plug-Ins/VST3"; AU="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3" "$AU"
for b in "$TMP"/p/plugin/vst3/*.vst3; do [ -d "$b" ] && { rm -rf "$VST3/$(basename "$b")"; ditto "$b" "$VST3/$(basename "$b")"; } >> "$LOG" 2>&1; done
for b in "$TMP"/p/plugin/au/*.component; do [ -d "$b" ] && { rm -rf "$AU/$(basename "$b")"; ditto "$b" "$AU/$(basename "$b")"; } >> "$LOG" 2>&1; done
# let Logic/GarageBand see the new Audio Unit straight away
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true

if pgrep -f "Acoustics Measure.app/Contents/MacOS" >/dev/null 2>&1; then
    status "Closing Acoustics Measure…"
    osascript -e 'tell application id "com.reluctantastronaut.acousticsmeasure" to quit' >/dev/null 2>&1 || true
    for i in 1 2 3 4 5 6 7 8 9 10; do pgrep -f "Acoustics Measure.app/Contents/MacOS" >/dev/null 2>&1 || break; sleep 0.5; done
    pkill -f "Acoustics Measure.app/Contents/MacOS" 2>/dev/null || true
fi
status "Installing Acoustics Measure in Applications…"
DEST="/Applications"
if ! { rm -rf "$DEST/$APPNAME" && ditto "$TMP/a/$APPNAME" "$DEST/$APPNAME"; } >> "$LOG" 2>&1; then
    DEST="$HOME/Applications"; mkdir -p "$DEST"
    { rm -rf "$DEST/$APPNAME" && ditto "$TMP/a/$APPNAME" "$DEST/$APPNAME"; } >> "$LOG" 2>&1 || fail "Couldn't copy Acoustics Measure into Applications."
fi
log "app installed in $DEST"

# ---------------------------------------------------------------- 4. Hi-Fi sound device (needs the password once)
NOTE=""
DDIR="$TMP/d/driver"
if [ -d "$DDIR/$DRIVER" ]; then
    NEWV="$(defaults read "$DDIR/$DRIVER/Contents/Info" RAAcousticsDriverBuild 2>/dev/null || echo new)"
    OLDV="$(defaults read "$HAL/$DRIVER/Contents/Info" RAAcousticsDriverBuild 2>/dev/null || echo none)"
    if [ "$NEWV" != "$OLDV" ]; then
        status "Adding the Hi-Fi sound device - macOS will ask for your password…"
        cp -R "$DDIR/$DRIVER" "$TMP/$DRIVER.install"
        if osascript -e "do shell script \"rm -rf '$HAL/$DRIVER' && mkdir -p '$HAL' && cp -R '$TMP/$DRIVER.install' '$HAL/$DRIVER' && chown -R root:wheel '$HAL/$DRIVER' && xattr -dr com.apple.quarantine '$HAL/$DRIVER'; killall coreaudiod\" with administrator privileges" >> "$LOG" 2>&1; then
            log "Hi-Fi device installed ($NEWV)"
            NOTE=" The Hi-Fi sound device 'RA Acoustics Hi-Fi' was added (sound may have paused for a second)."
            sleep 3
        else
            NOTE=" The Hi-Fi sound device was skipped (no password given) - press again when you want it."
        fi
    fi
fi

# ---------------------------------------------------------------- 5. open
status "Opening Acoustics Measure…"
open "$DEST/$APPNAME" >> "$LOG" 2>&1 || fail "Installed, but Acoustics Measure didn't open. Open it from $DEST."
echo "@done Installed. In Cubase: Studio > VST Plug-in Manager > rescan, then put Reluctant Astronaut Acoustics on the Control Room insert.$NOTE"
