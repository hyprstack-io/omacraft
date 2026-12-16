. "$REKTIFY_LIB"
require_sshd
needs_root
value=$(sshd_value permitrootlogin)
echo "PermitRootLogin ${value:-unknown}"
[ "$value" = no ] && pass || fail
