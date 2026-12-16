. "$REKTIFY_LIB"
list=/etc/pacman.d/mirrorlist
if ! grep -qE '^[[:space:]]*Server[[:space:]]*=[[:space:]]*https://' "$list"; then
    echo "$list has no HTTPS mirrors to keep. Generate a new list: reflector --protocol https --latest 20 --sort rate --save $list"
    exit 1
fi
sed -E 's|^([[:space:]]*Server[[:space:]]*=[[:space:]]*(http\|ftp)://)|#\1|' "$list" | install_file "$list" "$(stat -c %a "$list")"
if grep -qE '^[[:space:]]*Server[[:space:]]*=[[:space:]]*(http|ftp)://' /etc/pacman.conf; then
    echo "/etc/pacman.conf itself lists unencrypted servers; change those by hand."
fi
