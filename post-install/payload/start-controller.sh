#!/bin/bash
set -euo pipefail
ROOT='/Library/Application Support/BladeAUXNative'
/usr/bin/shasum -a 256 -c "$ROOT/expected-gpu.sha256" --quiet
exec "$ROOT/aux-controller" --serve
