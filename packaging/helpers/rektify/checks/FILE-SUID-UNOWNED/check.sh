. "$REKTIFY_LIB"
needs_root
unowned=$(find / -xdev \( -path /home -o -path /var/lib/docker -o -path /var/lib/containers -o -path /var/lib/containerd -o -path /var/lib/machines -o -path /var/lib/lxc \) -prune -o -type f \( -perm -4000 -o -perm -2000 \) -print 2>/dev/null \
    | while read -r f; do pacman -Qqo "$f" >/dev/null 2>&1 || echo "$f"; done)
[ -z "$unowned" ] && pass "All setuid/setgid programs come from packages."
echo "Setuid/setgid programs no package owns:"
echo "$unowned" | while read -r f; do echo "  $(stat -c '%A %U' "$f") $f"; done
fail
