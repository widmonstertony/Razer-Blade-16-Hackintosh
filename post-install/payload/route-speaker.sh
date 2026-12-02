#!/bin/bash
set -u
ROOT="$(cd "$(dirname "$0")" && pwd)"
LOG="$HOME/Library/Logs/BladeAudioRouting.log"
mkdir -p "$(dirname "$LOG")"

for attempt in $(jot 45 1); do
  if "$ROOT/audio-output-normal" --speaker >>"$LOG" 2>&1; then
    echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) speaker routing ready on attempt $attempt" >>"$LOG"
    exit 0
  fi
  sleep 2
done

echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) speaker routing unavailable after 90 seconds" >>"$LOG"
exit 1
