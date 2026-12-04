#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu
src=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
root=$(CDPATH= cd -- "$src/../.." && pwd)
sdk=${AUDIOUNITSDK:-"$HOME/Library/Caches/vesper-fm1/AudioUnitSDK-1.4.0"}
out=${TI_BUILD_DIR:-"$root/build/vesper/ti"}
bundle="$out/Vesper TI.component/Contents"
if [ ! -d "$sdk/include/AudioUnitSDK" ]; then
    mkdir -p "$(dirname "$sdk")"
    git clone --quiet --depth 1 --branch AudioUnitSDK-1.4.0 https://github.com/apple/AudioUnitSDK.git "$sdk"
fi
test "$(git -C "$sdk" rev-parse HEAD)" = bd98b31feff57a15989fcfab4cd86dc63382b1ac
mkdir -p "$bundle/MacOS" "$bundle/Resources" "$out/objects"
for source in "$sdk"/src/AudioUnitSDK/*.cpp; do
    name=$(basename "$source" .cpp)
    object="$out/objects/$name.o"
    if [ ! -f "$object" ] || [ "$source" -nt "$object" ]; then
        xcrun clang++ -std=c++23 -O2 -arch arm64 -arch x86_64 -mmacosx-version-min=12.0 -I"$sdk/include" -c "$source" -o "$object"
    fi
done
xcrun clang++ -std=c++23 -O2 -fobjc-arc -fvisibility=hidden -Wno-deprecated-declarations -arch arm64 -arch x86_64 -mmacosx-version-min=12.0 -I"$sdk/include" \
    "$src/Bridge.mm" "$src/VesperTI.mm" "$src/View.mm" "$out"/objects/*.o -bundle \
    -framework AudioUnit -framework AudioToolbox -framework CoreAudio -framework CoreMIDI \
    -framework CoreFoundation -framework AppKit -framework QuartzCore -o "$bundle/MacOS/VesperTI"
cp "$src/faceplate.jpg" "$bundle/Resources/faceplate.jpg"
cp "$src/Info.plist" "$bundle/Info.plist"
cp "$sdk/LICENSE.txt" "$bundle/Resources/AudioUnitSDK-LICENSE.txt"
codesign --force --sign "${TI_SIGN_IDENTITY:--}" --timestamp=none "$out/Vesper TI.component"
codesign --verify --strict "$out/Vesper TI.component"
echo "$out/Vesper TI.component"
receiver="$out/Vesper TI Audio.app/Contents"
mkdir -p "$receiver/MacOS"
xcrun clang++ -std=c++23 -O2 -fobjc-arc -Wno-deprecated-declarations -arch arm64 -arch x86_64 -mmacosx-version-min=12.0 \
    "$src/Receiver.mm" -framework AppKit -framework AVFoundation -framework CoreAudio -o "$receiver/MacOS/VesperTIAudio"
cp "$src/Receiver.plist" "$receiver/Info.plist"
codesign --force --sign "${TI_SIGN_IDENTITY:--}" --timestamp=none "$out/Vesper TI Audio.app"
codesign --verify --strict "$out/Vesper TI Audio.app"
echo "$out/Vesper TI Audio.app"
