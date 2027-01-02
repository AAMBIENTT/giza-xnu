#!/bin/bash
# quick.sh SECS : boot the current card again without rebuilding it
cd /home/claude/giza/fire; SECS=${1:-15} TO=${TO:-400} bash cardrun.sh bb.txt | tail -1
