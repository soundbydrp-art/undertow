#!/bin/sh
# UNDERTOW's build, from the repository's root (what the release workflow runs):
#   ./build.sh                      app/build/undertow.fwsc, the firmware (JieLi toolchain and AC79 SDK: GitHub Actions)
#   ./build.sh --host               the host simulator, app/build/host/undertow_host
#   ./build.sh --web                the browser emulator, app/build/emu
#   ./build.sh --release 0.1        a release package, app/build/undertow-0.1.fwsc
set -e
cd "$(dirname "$0")"
exec python3 base/tools/build.py app "$@"
