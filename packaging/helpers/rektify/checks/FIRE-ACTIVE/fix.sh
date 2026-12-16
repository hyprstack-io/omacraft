. "$REKTIFY_LIB"
pacman -S --needed --noconfirm ufw || exit 1
backup_file /etc/ufw/ufw.conf
backup_file /etc/default/ufw
ufw default deny incoming || exit 1
ufw default allow outgoing || exit 1
if systemctl is-active --quiet sshd.service || systemctl is-active --quiet sshd.socket; then
    ufw limit ssh || exit 1
fi
ufw --force enable || exit 1
systemctl enable ufw.service || exit 1
ufw status verbose
