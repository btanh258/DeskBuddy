#!/usr/bin/env bash
# Run one simulation. A quota refusal before the first serial byte is a skip.
set -euo pipefail

case "$1" in
  render)
    serial=sim-serial.log
    args=(--screenshot-part lcd --screenshot-time 90000 --screenshot-file screenshot.png)
    ;;
  dialog)
    serial=sim-dialog.log
    args=(--scenario tools/buttons.test.yaml)
    ;;
  *) exit 2 ;;
esac

log="wokwi-$1.log"
set +e
wokwi-cli . --diagram-file diagram-ci.json --timeout 180000 --serial-log-file "$serial" \
  "${args[@]}" 2>&1 | tee "$log"
status=("${PIPESTATUS[@]}")
set -e
result=${status[0]}
[[ ${status[1]} == 0 ]] || exit 1

if [[ $result == 1 && ! -s "$serial" ]] &&
    grep -Eq '^API Error: You have used up your Free plan monthly CI minute quota([.]|$)' "$log"; then
  echo "quota_exhausted=true" >> "$GITHUB_OUTPUT"
  if [[ $1 == render ]]; then
    skipped="LCD render and reminder dialogs"
  else
    skipped="Reminder dialogs"
  fi
  echo "::notice::Skipped: $skipped. Wokwi Free monthly CI minutes exhausted."
  echo "**Skipped — $skipped.** Wokwi Free monthly CI minutes exhausted. Run Sim test again when minutes are available." >> "$GITHUB_STEP_SUMMARY"
  exit 0
fi

# Timed runs must still have produced all expected evidence.
if [[ $result != 0 && $result != 42 ]]; then
  [[ $result == 1 ]] && grep -qi 'Connection timed out' "$log" || exit "$result"
fi
if [[ $1 == render ]]; then
  grep -Eq 'loop ms=[0-9]+ flush=[0-9]+ maxY=239' "$serial" ||
    { echo "::error::No full-height render recorded in the serial log."; exit 1; }
  [ "$(grep -c 'flush #' "$serial")" -ge 20 ] ||
    { echo "::error::Expected at least 20 display flushes."; exit 1; }
  test -s screenshot.png ||
    { echo "::error::Wokwi did not produce the LCD screenshot."; exit 1; }
else
  grep -Eq '^Dialog closed 7[[:space:]]*$' "$serial" ||
    { echo "::error::The dialog scenario did not reach its final assertion."; exit 1; }
fi
