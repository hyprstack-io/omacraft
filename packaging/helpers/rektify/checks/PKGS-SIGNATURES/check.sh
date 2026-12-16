. "$REKTIFY_LIB"
bad=$(grep -nE '^[[:space:]]*SigLevel[[:space:]]*=.*(Never|TrustAll)' /etc/pacman.conf /etc/pacman.d/*.conf 2>/dev/null)
grep -nE '^[[:space:]]*SigLevel' /etc/pacman.conf | sed 's/^/  /'
[ -z "$bad" ] && pass
echo "Signature checking is weakened here:"; echo "$bad" | sed 's/^/  /'
fail
