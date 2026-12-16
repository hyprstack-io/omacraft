. "$REKTIFY_LIB"
needs_root
found=$(find /etc /usr /opt /boot /var -xdev \( -path /var/lib/docker -o -path /var/lib/containers -o -path /var/lib/containerd -o -path /var/lib/machines -o -path /var/lib/lxc -o -path /var/lib/flatpak \) -prune -o \( -nouser -o -nogroup \) -print 2>/dev/null | head -n 100)
[ -z "$found" ] && pass "Every system file has a valid owner and group."
echo "$found" | while read -r f; do echo "  $(stat -c '%u:%g' "$f") $f"; done
fail
