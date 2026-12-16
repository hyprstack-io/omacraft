. "$REKTIFY_LIB"
max=$(awk '$1 == "PASS_MAX_DAYS" { print $2 }' /etc/login.defs | tail -n 1)
echo "PASS_MAX_DAYS = ${max:-unset}"
[ -n "$max" ] && [ "$max" -le 365 ] && pass || fail
