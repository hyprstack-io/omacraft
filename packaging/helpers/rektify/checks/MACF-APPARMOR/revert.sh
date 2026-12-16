systemctl disable apparmor.service
command -v limine-update >/dev/null && limine-update
echo "Restored the kernel command line; reboot to finish."
