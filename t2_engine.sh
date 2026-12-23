#!/bin/bash
# bash t2_engine.sh MODELS OUTDIR clip... : the real plugin engine over clips, five at a time
M=$(cygpath -aw $1); O=$2; shift 2; mkdir -p $O; CLI=$(cygpath -am ../pinball-vision-heatmap/plugin/bin/pinball_cli.exe); export M O CLI
one(){ n=$1; grep -q "^frames" $O/$n.txt 2>/dev/null && return; for d in data data_new data_blind D:/pinball-vision-training/test; do [ -f $d/$n.mkv ] && v=$d/$n.mkv; done; nice -n 10 "$CLI" "$M" "$(cygpath -aw $v)" 0 gpu > $O/$n.txt 2>/dev/null; }
export -f one; printf '%s\n' "$@" | xargs -P 5 -I{} bash -c 'one {}'
