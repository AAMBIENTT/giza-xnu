#!/bin/bash
# go.sh: wait for the kernel build if asked (W=1), then run and summarise
[ -f env.sh ] && . ./env.sh
cd /home/claude/giza; if [ -n "$W" ]; then for i in $(seq 1 32); do grep -q '~' /tmp/ci.txt && break; sleep 15; done; grep '~' /tmp/ci.txt; grep -iE ' error[: ]' /tmp/r.txt | head -5; bash newk.sh || exit 1; fi
bash bbrun.sh | grep -E 'rec-' | cut -c1-110; strings -a -n 8 /tmp/ramk.bin | grep -aE '^giza( keys| display)?: (pid|call|sandbox|privilege|first|swap|signal|refresh)|^giza (keys|display)[: ]' | grep -v '%' | sort | uniq -c | sort -rn | cut -c1-170 | head -${N:-30}; python3 crash.py | cut -c1-180 | head -${C:-90}
