pacman -S --needed --noconfirm audit || exit 1
systemctl enable --now auditd.service
