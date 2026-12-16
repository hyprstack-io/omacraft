. "$REKTIFY_LIB"
pacman -S --needed --noconfirm libpwquality || exit 1
[ -f /usr/lib/security/pam_pwquality.so ] || { echo "pam_pwquality.so is missing after install."; exit 1; }
# Only the password phase changes; auth/account/session still come from system-auth.
awk '
    /^[[:space:]]*-?password[[:space:]]/ {
        if (!done) {
            print "password\trequired\tpam_pwquality.so retry=3 minlen=12 difok=4 enforce_for_root"
            print "password\trequired\tpam_unix.so use_authtok shadow"
            done = 1
        }
        next
    }
    { print }
    END { if (!done) {
        print "password\trequired\tpam_pwquality.so retry=3 minlen=12 difok=4 enforce_for_root"
        print "password\trequired\tpam_unix.so use_authtok shadow"
    } }' /etc/pam.d/passwd | install_file /etc/pam.d/passwd 0644
