#!/bin/bash
# Builds the "RA Acoustics Hi-Fi" sound device: BlackHole (GPL-3.0, github.com/ExistentialAudio/BlackHole)
# renamed for Reluctant Astronaut Acoustics. Tidal plays into it; Acoustics Measure reads it, corrects the sound
# and sends it to the speakers. Runs on GitHub's Mac runners.
# usage: build-driver.sh <output folder>
set -euo pipefail
out="$(cd "${1:-.}" && pwd)"
BH_TAG="${BH_TAG:-v0.7.1}"
work="$(mktemp -d)"
git clone --depth 1 --branch "$BH_TAG" https://github.com/ExistentialAudio/BlackHole "$work/bh" \
  || git clone --depth 1 https://github.com/ExistentialAudio/BlackHole "$work/bh"
cd "$work/bh"
name="RA Acoustics Hi-Fi"
bundle="com.reluctantastronaut.acoustics.hifi"
# The name has spaces, which Xcode's preprocessor setting would split, so it is written into the source
# instead (BlackHole only sets these when they are not defined yet).
printf '#define kDriver_Name "%s"\n#define kPlugIn_BundleID "%s"\n#define kNumber_Of_Channels 2\n' "$name" "$bundle" > "$work/top.c"
cat BlackHole/BlackHole.c >> "$work/top.c" && mv "$work/top.c" BlackHole/BlackHole.c
xcodebuild -project BlackHole.xcodeproj -configuration Release -target BlackHole \
  CONFIGURATION_BUILD_DIR="$work/build" ARCHS="arm64 x86_64" ONLY_ACTIVE_ARCH=NO \
  CODE_SIGN_IDENTITY="-" CODE_SIGNING_REQUIRED=NO DEVELOPMENT_TEAM="" \
  PRODUCT_BUNDLE_IDENTIFIER=$bundle -quiet
drv="$work/build/BlackHole.driver"
# its own plug-in UUID, so it never collides with a real BlackHole install
uuid=$(uuidgen)
sed -i '' "s/e395c745-4eea-4d94-bb92-46224221047c/$uuid/" "$drv/Contents/Info.plist"
/usr/libexec/PlistBuddy -c "Add :RAAcousticsDriverBuild string $(git rev-parse --short HEAD)-2ch" "$drv/Contents/Info.plist"
codesign --force --deep --sign - "$drv"
rm -rf "$out/RAAcousticsHiFi.driver"
mv "$drv" "$out/RAAcousticsHiFi.driver"
cp LICENSE "$out/BlackHole-LICENSE.txt"
echo "$out/RAAcousticsHiFi.driver"
