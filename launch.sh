#!/bin/bash
# opens the packed app like a player would, then quits it like Cmd+Q does
cd "$(dirname "$0")"; mkdir -p results/5-launch try; ditto -x -k AlterFiveGDPS-Mac.zip try; A="$PWD/try/AlterFive GDPS Mac/AlterFive GDPS.app"; codesign --verify --strict "$A" && echo "signature ok"
open "$A"; sleep 25; screencapture -x results/5-launch/screen.png; osascript -e 'with timeout of 10 seconds' -e 'tell application id "com.avixel.alterfivegdps.mac" to quit' -e 'end timeout' 2>&1 & sleep 12
pgrep -l AlterFiveGDPS && echo "still running after quit"; L="$HOME/Library/Application Support/AlterFiveGDPS"; ls "$L"; cp "$L/log.txt" results/5-launch/; tail -12 "$L/log.txt" | cut -c1-160; exit 0
