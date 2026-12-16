. "$REKTIFY_LIB"
systemctl is-active --quiet systemd-resolved.service || { echo "systemd-resolved is not running; nothing to change."; exit 1; }
printf '%s\n' "# Written by REKTify. Remove this file to undo." "[Resolve]" "LLMNR=no" "MulticastDNS=no" \
    | install_file /etc/systemd/resolved.conf.d/90-hyprsec-multicast.conf
systemctl restart systemd-resolved.service && echo "Restarted systemd-resolved"
