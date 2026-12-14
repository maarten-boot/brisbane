#!/bin/sh
# T-R9 [S-R9]: brighton waits (bounded) for the engine control socket.
# usage: connect-wait.sh <prefix> <outdir> [emu]
# case A: GUI started 3 s before engine -> GUI connects, both alive, clean exit.
# case B: no engine, BRIGHTON_CONNECT_TIMEOUT=2 -> GUI exits within ~2-5 s.
P=${1:?prefix}; O=${2:?outdir}; E=${3:-mini}
export PATH=$P/bin:$PATH BRISTOL=$P/share/bristol BRIGHTON=$P/share/bristol
mkdir -p "$O"; rc=0
export BRISTOL_CACHE=$O/cache BRISTOL_LOG_CONSOLE=true
export LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu/pipewire-0.3/jack:$P/lib
DISP=:$((90 + $$ % 9))
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
export DISPLAY=$DISP; sleep 1

# case A
PORT=15201
brighton -$E -jack -port $PORT > "$O/A-gui.log" 2>&1 & GUI=$!
sleep 3
bristol -rate 48000 -count 1024 -$E -jack -midi seq -port $PORT > "$O/A-eng.log" 2>&1 & ENG=$!
sleep 6
ga=no; ea=no
kill -0 $GUI 2>/dev/null && ga=yes; kill -0 $ENG 2>/dev/null && ea=yes
grep -q 'engine not reachable' "$O/A-gui.log" && ga=no
kill -INT $GUI 2>/dev/null; sleep 2; kill -INT $ENG 2>/dev/null
wait $GUI; wait $ENG
if [ $ga = yes ] && [ $ea = yes ]; then echo "A gui-first: PASS"; else echo "A gui-first: FAIL (gui=$ga eng=$ea)"; rc=1; fi

# case B
PORT=15202
t0=$(date +%s)
BRIGHTON_CONNECT_TIMEOUT=2 timeout 20 brighton -$E -jack -port $PORT > "$O/B-gui.log" 2>&1; brc=$?
dt=$(( $(date +%s) - t0 ))
if [ $brc -ne 124 ] && [ $dt -ge 2 ] && [ $dt -le 6 ] && grep -q 'engine not reachable' "$O/B-gui.log"; then
	echo "B no-engine: PASS (${dt}s)"
else
	echo "B no-engine: FAIL (rc=$brc, ${dt}s)"; rc=1
fi

kill $XV 2>/dev/null; wait $XV 2>/dev/null
exit $rc
