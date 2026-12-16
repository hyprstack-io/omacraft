systemctl disable --now sshd.service
systemctl disable --now sshd.socket 2>/dev/null
true
