#!/bin/bash
# runs on a Mac: "AlterFive GDPS.app" for Intel, macOS 10.8 and later
set -e; cd "$(dirname "$0")"; APP="out/AlterFive GDPS.app"; rm -rf out obj; mkdir -p obj "$APP/Contents/MacOS"
F="-arch x86_64 -mmacosx-version-min=10.8 -O2 -g -fno-strict-aliasing -fwrapv -mdynamic-no-pic -w"
for f in hle main audio gmd import discord plus update posix/posix; do clang $F -c runtime/$f.c -o obj/$(basename $f).o; done
clang $F -fno-objc-arc -c runtime/posix/mac.m -o obj/mac.o
# the translated game needs 32-bit addresses: program at the bottom of memory, not movable
clang -arch x86_64 -mmacosx-version-min=10.8 -Wl,-no_pie -Wl,-pagezero_size,0x1000 obj/*.o -Wl,-force_load,libgame.a -framework Cocoa -framework CoreText -framework AudioToolbox -framework OpenGL -lz -o "$APP/Contents/MacOS/AlterFiveGDPS"
cp -R resources "$APP/Contents/Resources"
cat > "$APP/Contents/Info.plist" <<'P'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>AlterFive GDPS</string><key>CFBundleIdentifier</key><string>com.avixel.alterfivegdps.mac</string>
<key>CFBundleExecutable</key><string>AlterFiveGDPS</string><key>CFBundleIconFile</key><string>icon</string><key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.3.1</string><key>CFBundleVersion</key><string>1</string><key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
<key>LSMinimumSystemVersion</key><string>10.8</string><key>LSApplicationCategoryType</key><string>public.app-category.games</string>
<key>NSPrincipalClass</key><string>NSApplication</string><key>NSHighResolutionCapable</key><true/>
</dict></plist>
P
dsymutil "$APP/Contents/MacOS/AlterFiveGDPS" -o out/AlterFiveGDPS.dSYM 2>/dev/null || true; strip -S "$APP/Contents/MacOS/AlterFiveGDPS"
codesign --force --sign - "$APP"
otool -l "$APP/Contents/MacOS/AlterFiveGDPS" | grep -A4 -E 'LC_VERSION_MIN|LC_BUILD|LC_MAIN|LC_UNIXTHREAD|LC_DYLD|CHAINED' | head -30; otool -l "$APP/Contents/MacOS/AlterFiveGDPS" | grep -A3 'segname __PAGEZERO' | head -4; otool -hv "$APP/Contents/MacOS/AlterFiveGDPS" | tail -1
otool -L "$APP/Contents/MacOS/AlterFiveGDPS"; nm -u "$APP/Contents/MacOS/AlterFiveGDPS" > out/symbols.txt
