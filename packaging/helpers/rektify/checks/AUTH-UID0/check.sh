. "$REKTIFY_LIB"
extra=$(awk -F: '$3 == 0 && $1 != "root" { print $1 }' /etc/passwd)
[ -z "$extra" ] && pass "Only root has UID 0."
echo "Accounts with UID 0 besides root:"; printf '  %s\n' $extra
fail
