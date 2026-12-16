. "$REKTIFY_LIB"
printf '%s\n' "# Written by REKTify. Remove this file to undo." "[Journal]" "Storage=persistent" \
    | install_file /etc/systemd/journald.conf.d/90-hyprsec.conf
systemctl restart systemd-journald.service
