#!/usr/bin/env bash
# Offline regression checks for the Sim test workflow.
set -euo pipefail
runner="$PWD/tools/wokwi_ci.sh"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cd "$tmp"
export GITHUB_OUTPUT="$tmp/output" GITHUB_STEP_SUMMARY="$tmp/summary" PATH="$tmp:$PATH"
cat > wokwi-cli <<'EOF'
#!/usr/bin/env bash
echo "$MESSAGE" >&2
exit "$CODE"
EOF
chmod +x wokwi-cli

quota='API Error: You have used up your Free plan monthly CI minute quota. Please upgrade to a paid plan at https://wokwi.com/pricing.'
check() {
  local expected=$1 phase=$2 status=0
  : > "$GITHUB_OUTPUT"
  : > "$GITHUB_STEP_SUMMARY"
  CODE=$3 MESSAGE=$4 bash "$runner" "$phase" > result || status=$?
  local actual=pass
  if [[ -s $GITHUB_OUTPUT ]]; then
    grep -qx 'quota_exhausted=true' "$GITHUB_OUTPUT"
    grep -q 'Skipped' "$GITHUB_STEP_SUMMARY"
    [[ $status == 0 ]]
    actual=skip
  elif [[ $status != 0 ]]; then
    actual=fail
  fi
  if [[ $actual != "$expected" ]]; then
    cat result
    echo "$phase: expected $expected, got $actual" >&2
    exit 1
  fi
}

touch sim-serial.log
check skip render 1 "$quota"
check fail render 1 'API Error: Invalid token'
check fail render 1 'Free plan monthly CI minute quota'
check fail render 7 'Connection failed'
echo 'loop ms=1 flush=20 maxY=239' > sim-serial.log
for i in {1..20}; do echo "flush #$i"; done >> sim-serial.log
check fail render 0 ''  # missing screenshot
echo image > screenshot.png
check pass render 42 ''
check fail render 1 "$quota"  # simulation already started
check skip dialog 1 "$quota"
echo 'Dialog closed 6' > sim-dialog.log
check fail dialog 0 ''
echo 'Dialog closed 7' >> sim-dialog.log
check pass dialog 0 ''
check pass dialog 1 'Connection timed out'
echo 'Wokwi result checks passed.'
