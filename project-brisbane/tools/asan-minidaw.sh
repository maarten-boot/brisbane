#!/bin/sh
# P4.4 (T-V24): run mini-daw (not sanitized) with gcc's libasan preloaded, so ASan-built plugins load in it.
# Use as the MINIDAW of minidaw-vst3.sh / gui-smoke-vst3.sh:
#   ASAN_LOG_DIR=$PWD/tmp/t-v24/asan MINIDAW=$PWD/project-brisbane/tools/asan-minidaw.sh \
#     project-brisbane/tools/minidaw-vst3.sh $PWD/tmp/v3asan $PWD/tmp/t-v24/md
# Reports go to $ASAN_LOG_DIR/asan.<pid> (one per process with an error); none = clean.
# env: MINIDAW_REAL (default ../mini-daw/build/src/mini-daw next to this repo), ASAN_LOG_DIR (required),
#      ASAN_EXTRA (more ASAN_OPTIONS, ':'-separated)
TOP=$(cd "$(dirname "$0")/../.." && pwd)
REAL=${MINIDAW_REAL:-$TOP/../mini-daw/build/src/mini-daw}
: "${ASAN_LOG_DIR:?set ASAN_LOG_DIR}"
mkdir -p "$ASAN_LOG_DIR"
LIB=$(gcc -print-file-name=libasan.so)
# detect_leaks=0: JUCE/host leaks at exit are not the target (T-V23 counts the Brighton leaks)
export ASAN_OPTIONS="detect_leaks=0:log_path=$ASAN_LOG_DIR/asan${ASAN_EXTRA:+:$ASAN_EXTRA}"
export LD_PRELOAD="$LIB${LD_PRELOAD:+:$LD_PRELOAD}" # exported: an assignment before exec is not passed on by every sh
exec "$REAL" "$@"
