#!/bin/sh
# Smoke test: mount mallocfs, abuse it, unmount. Usage: ./test.sh [path to binary]
set -eu
BIN="${1:-./mallocfs}"
MNT="$(mktemp -d)"
TMP="$(mktemp)"
cleanup() { cd /; fusermount3 -u "$MNT" 2>/dev/null || true; rmdir "$MNT" 2>/dev/null || true; rm -f "$TMP"; }
trap cleanup EXIT
fail() { echo "FAIL: $1"; exit 1; }

"$BIN" "$MNT"
cd "$MNT"

echo durable > f
[ "$(cat f)" = durable ] || fail "write/read"
echo more >> f
[ "$(wc -l < f)" -eq 2 ] || fail "append"
truncate -s 3 f
[ "$(cat f)" = dur ] || fail "truncate"
echo new > f
[ "$(cat f)" = new ] || fail "overwrite"

mkdir -p a/b/c
echo hi > a/b/c/deep
mv a/b/c/deep a/shallow
mv a z
[ "$(cat z/shallow)" = hi ] || fail "rename"
echo old > target; echo fresh > source; mv source target
[ "$(cat target)" = fresh ] || fail "rename over existing file"
rmdir z 2>/dev/null && fail "rmdir of non-empty dir succeeded"

dd if=/dev/urandom of="$TMP" bs=1M count=16 2>/dev/null
cp "$TMP" big
cmp -s "$TMP" big || fail "16 MB round trip"

printf x | dd of=sparse bs=1 seek=1048576 2>/dev/null
[ "$(wc -c < sparse)" -eq 1048577 ] || fail "sparse write size"
[ "$(head -c 1048576 sparse | tr -d '\0' | wc -c)" -eq 0 ] || fail "sparse hole not zeroed"

rm -r z f target big sparse
[ -z "$(ls -A)" ] || fail "cleanup"
cat nope 2>/dev/null && fail "read of missing file succeeded"

echo "PASS: all data durably stored in RAM"
