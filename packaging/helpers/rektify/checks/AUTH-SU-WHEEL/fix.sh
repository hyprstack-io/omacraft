. "$REKTIFY_LIB"
members=$(getent group wheel | cut -d: -f4)
if [ -z "$members" ]; then
    echo "No one is in the wheel group, so this would leave no one able to use su. Add your account first: gpasswd -a USER wheel"
    exit 1
fi
for f in /etc/pam.d/su /etc/pam.d/su-l; do
    [ -f "$f" ] || continue
    grep -qE '^[[:space:]]*auth[[:space:]]+required[[:space:]]+pam_wheel\.so' "$f" && continue
    if grep -qE '^#[[:space:]]*auth[[:space:]]+required[[:space:]]+pam_wheel\.so use_uid' "$f"; then
        sed -E '0,/^#[[:space:]]*(auth[[:space:]]+required[[:space:]]+pam_wheel\.so use_uid)/s//\1/' "$f"
    else
        # Put it straight after pam_rootok so root can still su to anyone.
        awk '{ print } /^auth[[:space:]]+sufficient[[:space:]]+pam_rootok\.so/ && !done { print "auth            required        pam_wheel.so use_uid"; done = 1 }' "$f"
    fi | install_file "$f" "$(stat -c %a "$f")"
    grep -qE '^auth[[:space:]]+required[[:space:]]+pam_wheel\.so' "$f" || { echo "Could not add pam_wheel to $f."; exit 1; }
done
