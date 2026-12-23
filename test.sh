#!/bin/bash
# runs the built app with the scripts in tests/, each on a fresh save folder; pictures and logs go to results/
cd "$(dirname "$0")"; mkdir -p results; H=$PWD; B="$H/out/AlterFive GDPS.app/Contents/MacOS/AlterFiveGDPS"; sw_vers; uname -m; sysctl -n machdep.cpu.brand_string
for t in tests/*.txt; do n=$(basename $t .txt); s="$H/results/$n-save"; mkdir -p "$s" "results/$n"; sed "s/show_fps=0/show_fps=1/" resources/config.ini > "$s/config.ini"; (cd results/$n
 AF_NOBOX=1 AF_FPS=60 AF_RENDER=720 AF_SCRIPT="$H/$t" AF_SAVE="$s" AF_GMD_OPEN="$H/tests/level.gmd" AF_GMD_SAVE="$H/results/$n/export.gmd" AF_EXPORT="$H/results/$n/save.afsave" "$B" > out.txt 2>&1 & p=$!
 for i in 1 2 3 4 5 6; do sleep 10; kill -0 $p 2>/dev/null && screencapture -x screen$i.png; done & 
 for i in $(seq 1 ${LIMIT:-150}); do kill -0 $p 2>/dev/null || break; sleep 1; done; if kill -0 $p 2>/dev/null; then echo "$n: still running, stopped"; sample $p 1 -file sample.txt >/dev/null 2>&1; kill -9 $p; else wait $p; e=$?; echo "$n: exit $e"; [ $e = 0 ] && touch ok; fi
 for f in *.ppm; do [ -f "$f" ] && sips -s format png "$f" --out "${f%.ppm}.png" >/dev/null 2>&1 && rm "$f"; done
 grep -qE 'FATAL|Failed to save' out.txt && rm -f ok
 # F12 must leave a picture in Pictures/AlterFive, and the third of 3-mac's sound levels is taken while minimized
 if [ $n = 3-mac ]; then cp ~/Pictures/AlterFive/*.png . || rm -f ok; [ "$(grep -o 'audio peak [0-9]*' out.txt | sed -n 3p)" = 'audio peak 0' ] || { echo 'not silent while minimized'; rm -f ok; }; fi
 # 5-options drags the Options window's Music slider to 60%
 if [ $n = 5-options ]; then grep -q '^music_vol=6[0-9][0-9]' "$s/settings.ini" || { echo 'the volume slider kept nothing'; rm -f ok; }; fi
 # 2-edit presses F3 (Preview Mode) and F5 (hitboxes) in the editor
 if [ $n = 2-edit ]; then { grep -q '^preview_mode=1000' "$s/settings.ini" && grep -q 'hitboxes>true' "$s/UserDefault.xml"; } || { echo 'F3 or F5 did nothing in the editor'; rm -f ok; }; fi
 tail -n 45 out.txt | cut -c1-220)
 [ -f "results/$n/ok" ] || { echo "$n FAILED"; bad=1; }
done
ls ~/Library/Logs/DiagnosticReports 2>/dev/null | grep -i alter | while read f; do cp ~/Library/Logs/DiagnosticReports/"$f" results/; done; exit ${bad:-0}
