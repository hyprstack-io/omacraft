. "$REKTIFY_LIB"
needs_root
hits=$(grep -HnE '^[^#]*NOPASSWD:[[:space:]]*ALL[[:space:]]*$' /etc/sudoers /etc/sudoers.d/* 2>/dev/null)
[ -z "$hits" ] && pass "No rule grants passwordless access to every command."
echo "Passwordless root rules:"; echo "$hits" | sed 's/^/  /'
fail
