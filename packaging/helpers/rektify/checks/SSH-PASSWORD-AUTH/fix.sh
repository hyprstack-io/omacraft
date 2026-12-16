. "$REKTIFY_LIB"
# Turning off passwords with no key in place locks every remote user out.
keys=0
while IFS=: read -r _ _ uid _ _ home _; do
    [ "$uid" -ge 1000 ] 2>/dev/null || [ "$uid" = 0 ] || continue
    [ -s "$home/.ssh/authorized_keys" ] && keys=1
done < /etc/passwd
if [ $keys = 0 ]; then
    echo "No account has ~/.ssh/authorized_keys. Set up key login first (see the manual steps)."
    exit 1
fi
install_sshd_dropin 05-hyprsec-passwords.conf "PasswordAuthentication no" "KbdInteractiveAuthentication no"
