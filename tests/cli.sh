#!/usr/bin/env bash
set -euo pipefail
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
bin=./quota-window-sim

"$bin" examples/burst.csv 2 > "$tmp/out"
diff -u examples/expected.csv "$tmp/out"
printf 'ok: canonical burst comparison\n'

"$bin" examples/burst.csv 2 fair > "$tmp/out"
awk 'NR==1 || /^fair,/' examples/expected.csv > "$tmp/want"
diff -u "$tmp/want" "$tmp/out"
printf 'ok: selecting fair policy\n'

printf 'arrival,tenant,job,duration\r\n1000000000,a,last,5\r\n0,a,first,2\r\n2,a,middle,3\r\n' > "$tmp/gaps"
"$bin" "$tmp/gaps" 1 > "$tmp/out"
grep -Fx 'fifo,all,3,0,0,0,1000000005' "$tmp/out"
grep -Fx 'fair,all,3,0,0,0,1000000005' "$tmp/out"
printf 'ok: large idle gaps, simultaneous completion and arrival, unsorted CRLF trace\n'

printf 'arrival,tenant,job,duration\n0,z,a,2\n0,a,b,3\n' > "$tmp/ties"
"$bin" "$tmp/ties" 1 fair > "$tmp/out"
grep -Fx 'fair,tenant:z,1,0,0,0,2' "$tmp/out"
grep -Fx 'fair,tenant:a,1,2,2,2,5' "$tmp/out"
printf 'ok: equal priorities preserve input order across tenants\n'

bad() {
    local msg="$1"
    shift
    local rc=0
    "$bin" "$@" > "$tmp/stdout" 2> "$tmp/stderr" || rc=$?
    test "$rc" -eq 2
    test ! -s "$tmp/stdout"
    grep -Fq "$msg" "$tmp/stderr"
}
printf 'arrival,tenant,job,duration\n0,a,same,1\n0,b,same,1\n' > "$tmp/bad"
bad 'duplicate job ID' "$tmp/bad" 1
printf 'ok: duplicate job ID rejected\n'
printf 'arrival,tenant,job,duration\n0,a,j,0\n' > "$tmp/bad"
bad 'invalid number: 0' "$tmp/bad" 1
printf 'ok: zero duration rejected\n'
printf 'arrival,tenant,job,duration\n' > "$tmp/bad"
bad 'at least one job' "$tmp/bad" 1
printf 'ok: empty trace rejected\n'
bad 'invalid number: 0' examples/burst.csv 0
bad 'policy must be' examples/burst.csv 2 unexpected
printf 'ok: invalid worker count and policy rejected\n'
