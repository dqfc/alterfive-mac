#!/bin/bash
# packs the built app, the readme and a shortcut to Applications into AlterFiveGDPS-Mac.dmg (HFS+ and zlib, which macOS 10.8 can read)
set -e; cd "$(dirname "$0")"; D=out/dmg; mkdir -p $D; cp -R "out/AlterFive GDPS.app" README.txt $D/; ln -s /Applications $D/Applications
codesign --verify --strict "$D/AlterFive GDPS.app"
# on GitHub's Macs hdiutil sometimes finds the disk image busy
for i in 1 2 3 4 5; do hdiutil create -volname "AlterFive GDPS" -srcfolder $D -fs HFS+ -format UDZO -ov AlterFiveGDPS-Mac.dmg && break; [ $i = 5 ] && exit 1; sleep 10; done
hdiutil verify AlterFiveGDPS-Mac.dmg; ls -la AlterFiveGDPS-Mac.dmg
