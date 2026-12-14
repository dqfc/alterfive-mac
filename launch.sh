#!/bin/bash
# opens the DMG and copies the app out like a player would, starts it, then quits it like Cmd+Q does
cd "$(dirname "$0")"; R=results/5-launch; mkdir -p $R try mnt; bad=0
hdiutil attach AlterFiveGDPS-Mac.dmg -nobrowse -readonly -mountpoint "$PWD/mnt" >/dev/null || exit 1; ls -la mnt; [ "$(readlink mnt/Applications)" = /Applications ] || { echo "no Applications shortcut"; bad=1; }
cp -R "mnt/AlterFive GDPS.app" try/; hdiutil detach "$PWD/mnt" >/dev/null; A="$PWD/try/AlterFive GDPS.app"; codesign --verify --strict "$A" && echo "signature ok" || bad=1
open "$A"; sleep 25; screencapture -x $R/screen.png; osascript -e 'with timeout of 10 seconds' -e 'tell application id "com.avixel.alterfivegdps.mac" to quit' -e 'end timeout' 2>&1 & sleep 40
pgrep -x AlterFiveGDPS && { echo "still running after quit"; bad=1; }
L="$HOME/Library/Application Support/AlterFiveGDPS"; ls "$L"; cp "$L/log.txt" $R/; tail -12 "$L/log.txt" | cut -c1-160; tail -1 "$L/log.txt" | grep -q '^bye' || { echo "did not close normally"; bad=1; }; exit $bad
