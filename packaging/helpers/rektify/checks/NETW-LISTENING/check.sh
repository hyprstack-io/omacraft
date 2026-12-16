. "$REKTIFY_LIB"
needs_root
open=$(ss -H -tulpn 2>/dev/null | awk '
    { split($5, a, /:[^:]*$/); addr = a[1]; gsub(/[\[\]]/, "", addr); sub(/%.*/, "", addr) }
    addr ~ /^127\./ || addr == "::1" { next }
    { proc = $7; gsub(/users:\(\("|".*/, "", proc); printf "  %-4s %-28s %s\n", $1, $5, proc }' | sort -u)
[ -z "$open" ] && pass "Nothing listens on a non-loopback address."
echo "Listening for connections from other machines:"
echo "$open"
fail
