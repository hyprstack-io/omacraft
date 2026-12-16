. "$REKTIFY_LIB"
needs_root
weak=$(awk -F: '$2 ~ /^\$(1|2|2a)\$/ || $2 ~ /^[A-Za-z0-9.\/]{13}$/ { print $1 }' /etc/shadow)
[ -z "$weak" ] && pass "All password hashes use a strong algorithm."
echo "Accounts with weak password hashes:"; printf '  %s\n' $weak
fail
