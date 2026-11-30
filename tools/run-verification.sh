#!/bin/sh
# run-verification.sh — the full local verification pass for Wave Grid
# Native: C++ test harness against the TypeScript fixtures, the app
# binary's own --render-fixture compared against the same reference,
# and the Xvfb GUI smoke run. Run from the repo root after building.
set -e
cd "$(dirname "$0")/.."

APP=$(find build -name 'Wave Grid Native' -type f -path '*Release*' | head -1)
if [ -z "$APP" ]; then
    APP=$(find build -name 'Wave Grid Native' -type f | head -1)
fi
TESTS=build/WaveGridNativeTests

echo "== C++ test harness vs TypeScript fixtures =="
"$TESTS" fixtures

echo
echo "== App binary --render-fixture vs the same reference =="
"$APP" --render-fixture fixtures/reference-main.json /tmp/wgn-render.wav /tmp/wgn-render.json
cat /tmp/wgn-render.json
node tools/compare-wav.mjs /tmp/wgn-render.wav fixtures/reference-main

echo
echo "== GUI smoke run under Xvfb =="
WG_SMOKE=1 WG_SMOKE_PNG="$PWD/build/smoke.png" xvfb-run -a -s "-screen 0 1100x760x24" "$APP"
ls -la build/smoke.png
echo "ALL VERIFICATION STEPS DONE"
