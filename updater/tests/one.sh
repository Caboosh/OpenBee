#!/bin/bash
# one.sh name mode hex simargs...
cd ~/sim; n=$1 mode=$2 hex=$3; shift 3
[ -n "$KEEP" ] || rm -f $n.flash; ./sim $n.flash $n.log "$@" >$n.pts 2>$n.err & s=$!
for i in $(seq 50); do [ -s $n.pts ] && break; sleep .05; done
if [ $mode = official ]; then r=$(timeout 50 xvfb-run -a mono T.exe official $(cat $n.pts) ~/dec/u.exe $hex 2>&1); else r=$(timeout 50 mono T.exe $mode $(cat $n.pts) $hex 2>&1); fi
sleep .2; kill $s 2>/dev/null; wait $s 2>/dev/null; echo "== $n: $(cat $n.err)"; echo "$r" | head -14
