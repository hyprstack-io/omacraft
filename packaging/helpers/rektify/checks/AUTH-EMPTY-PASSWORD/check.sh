. "$REKTIFY_LIB"
needs_root
users=$(awk -F: '$2 == "" { print $1 }' /etc/shadow)
[ -z "$users" ] && pass "Every account has a password or is locked."
echo "Accounts with an empty password:"; printf '  %s\n' $users
fail
