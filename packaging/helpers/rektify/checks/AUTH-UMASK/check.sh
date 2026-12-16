. "$REKTIFY_LIB"
umask=$(awk '$1 == "UMASK" { print $2 }' /etc/login.defs | tail -n 1)
umask=${umask:-022}
echo "UMASK = $umask"
# Stricter means every bit of 027 is set.
[ $(( 8#$umask & 8#027 )) = $(( 8#027 )) ] && pass || fail
