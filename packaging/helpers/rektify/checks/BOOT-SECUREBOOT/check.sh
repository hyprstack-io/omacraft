. "$REKTIFY_LIB"
[ -d /sys/firmware/efi ] || not_applicable "This system did not boot in UEFI mode."
var=$(ls /sys/firmware/efi/efivars/SecureBoot-* 2>/dev/null | head -n 1)
[ -n "$var" ] || fail "The firmware does not expose a SecureBoot variable."
state=$(od -An -t u1 -j 4 -N 1 "$var" | tr -d ' ')
[ "$state" = 1 ] && pass "Secure Boot is enabled." || fail "Secure Boot is disabled."
