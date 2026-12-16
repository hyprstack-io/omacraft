. "$REKTIFY_LIB"
sed -E 's/^([[:space:]]*)SigLevel[[:space:]]*=.*(Never|TrustAll).*/\1SigLevel = Required DatabaseOptional/' /etc/pacman.conf \
    | install_file /etc/pacman.conf 0644
grep -nE '^[[:space:]]*SigLevel' /etc/pacman.conf
