. "$REKTIFY_LIB"
for svc in chronyd ntpd; do
    systemctl is-active --quiet $svc.service && pass "$svc is running."
done
ntp=$(timedatectl show -p NTP --value 2>/dev/null)
synced=$(timedatectl show -p NTPSynchronized --value 2>/dev/null)
[ -n "$ntp" ] || fail "Could not ask systemd-timedated for the NTP state."
echo "NTP=$ntp NTPSynchronized=$synced"
[ "$ntp" = yes ] && pass "Network time sync is on."
fail "Network time sync is off."
