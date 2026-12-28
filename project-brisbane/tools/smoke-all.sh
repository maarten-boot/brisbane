#!/bin/bash
# Headless smoke test of every Bristol emulation (Tests.md T-R8).
# For each emulation: start engine (JACK via PipeWire libjack), wait for the
# control socket, start the GUI on a private Xvfb display, wait, then check
# both processes are alive and JACK ports exist; stop with SIGINT and check
# both exit.
#
# usage: smoke-all.sh <install-prefix> <outdir> [emulation ...]
# env:   WAIT (seconds alive, default 6), AUDIO (jack|alsa, default jack),
#        ENGARGS (extra engine args, e.g. "-audiodev plughw:0,0")
set -u
P=$1; O=$2; shift 2
EMUS=${*:-mini explorer voyager memory sonic6 mg1 hammond b3 prophet pro52 pro10 pro1 rhodes rhodesbass roadrunner bitone bit99 bit100 stratus trilogy obx obxa axxe odyssey arp2600 solina polysix poly800 monopoly ms20 vox voxM2 juno jupiter bme700 bm dx cs80 sidney melbourne granular aks mixer}
WAIT=${WAIT:-6}
AUDIO=${AUDIO:-jack}
ENGARGS=${ENGARGS:-}
mkdir -p "$O"
export PATH=$P/bin:$PATH BRISTOL=$P/share/bristol BRIGHTON=$P/share/bristol
export BRISTOL_CACHE=$O/cache BRISTOL_LOG_CONSOLE=true
export LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu/pipewire-0.3/jack:$P/lib
DISP=:${DISP:-$((90 + RANDOM % 9))}
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
export DISPLAY=$DISP
sleep 1
PORT=15100
pass=0; fail=0
printf "%-12s %-6s %-6s %-6s %-9s %s\n" emulation engine gui ports exit result > "$O/summary.txt"
for e in $EMUS; do
	PORT=$((PORT + 1)); d=$O/$e; mkdir -p "$d"
	stdbuf -oL -eL bristol -rate 48000 -count 1024 -$e -$AUDIO -midi seq -port $PORT $ENGARGS > "$d/eng.log" 2>&1 & ENG=$!
	for i in $(seq 50); do grep -q "Opened listening control socket" "$d/eng.log" && break; sleep 0.2; done
	stdbuf -oL -eL brighton -$e -$AUDIO -port $PORT > "$d/gui.log" 2>&1 & GUI=$!
	sleep "$WAIT"
	kill -0 $ENG 2>/dev/null && ea=yes || ea=NO
	kill -0 $GUI 2>/dev/null && ga=yes || ga=NO
	if [ "$AUDIO" = jack ]; then
		pw-link -o 2>/dev/null | grep -q "^bristol:out_left" && pa=yes || pa=NO
	else
		pa=n/a
	fi
	kill -INT $GUI 2>/dev/null; sleep 2; kill -INT $ENG 2>/dev/null
	for i in $(seq 25); do kill -0 $ENG 2>/dev/null || kill -0 $GUI 2>/dev/null || break; sleep 0.2; done
	if kill -0 $ENG 2>/dev/null || kill -0 $GUI 2>/dev/null; then
		ex=HUNG; kill -9 $ENG $GUI 2>/dev/null
	else
		ex=clean
	fi
	wait $ENG 2>/dev/null; wait $GUI 2>/dev/null
	if grep -qiE "segmentation|core dumped|double free|stack smashing|abort" "$d/eng.log" "$d/gui.log"; then ex=CRASH; fi
	if [ $ea = yes ] && [ $ga = yes ] && [ $pa != NO ] && [ $ex = clean ]; then r=PASS; pass=$((pass+1)); else r=FAIL; fail=$((fail+1)); fi
	printf "%-12s %-6s %-6s %-6s %-9s %s\n" "$e" $ea $ga $pa $ex $r >> "$O/summary.txt"
done
kill $XV 2>/dev/null
echo "pass=$pass fail=$fail" >> "$O/summary.txt"
cat "$O/summary.txt"
[ $fail = 0 ]
