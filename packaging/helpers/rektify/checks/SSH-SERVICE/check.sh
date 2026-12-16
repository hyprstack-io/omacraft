. "$REKTIFY_LIB"
require_sshd
active=$(systemctl is-active sshd.service 2>/dev/null)
enabled=$(systemctl is-enabled sshd.service 2>/dev/null)
echo "sshd.service: $active, $enabled"
socket=$(systemctl is-active sshd.socket 2>/dev/null)
[ "$socket" = active ] && echo "sshd.socket: active"
if [ "$active" = active ] || [ "$enabled" = enabled ] || [ "$socket" = active ]; then
    fail "The SSH server is on. That is fine if you use it; otherwise turn it off."
fi
pass "The SSH server is off."
