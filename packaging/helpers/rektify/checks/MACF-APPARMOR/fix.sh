. "$REKTIFY_LIB"
conf=/etc/default/limine
if [ ! -f "$conf" ] || ! has limine-update; then
    echo "Automatic setup only supports Limine (/etc/default/limine). Follow the manual steps for your bootloader."
    exit 1
fi
pacman -S --needed --noconfirm apparmor || exit 1
lsm="lsm=landlock,lockdown,yama,integrity,apparmor,bpf"
if grep -q 'lsm=' "$conf"; then
    sed -E "s/lsm=[^\" ]*/$lsm/" "$conf" | install_file "$conf" "$(stat -c %a "$conf")"
else
    awk -v add="$lsm" '!done && /^KERNEL_CMDLINE\[default\]\+?="/ { sub(/"$/, " " add "\""); done = 1 } { print }' "$conf" \
        | install_file "$conf" "$(stat -c %a "$conf")"
fi
grep -q "$lsm" "$conf" || { echo "Could not find KERNEL_CMDLINE[default] in $conf."; exit 1; }
limine-update || exit 1
systemctl enable apparmor.service || exit 1
echo "AppArmor will be active after a reboot."
