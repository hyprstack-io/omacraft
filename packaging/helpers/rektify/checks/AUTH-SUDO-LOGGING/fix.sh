. "$REKTIFY_LIB"
target=/etc/sudoers.d/90-hyprsec
tmp=$(mktemp)
printf '%s\n' '# Written by REKTify. Remove this file to undo.' 'Defaults use_pty' 'Defaults logfile="/var/log/sudo.log"' > "$tmp"
# A broken sudoers file locks everyone out of sudo, so validate before installing.
if ! visudo -cf "$tmp"; then rm -f "$tmp"; echo "visudo rejected the drop-in."; exit 1; fi
install_file "$target" 0440 < "$tmp"
rm -f "$tmp"
visudo -c || exit 1
