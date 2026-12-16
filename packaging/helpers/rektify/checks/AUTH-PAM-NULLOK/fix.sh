. "$REKTIFY_LIB"
empty=$(awk -F: '$2 == "" { print $1 }' /etc/shadow)
if [ -n "$empty" ]; then
    echo "These accounts have no password and would be locked out: $empty"
    echo "Set a password or lock them first (see AUTH-EMPTY-PASSWORD)."
    exit 1
fi
for f in $(grep -lE '^[[:space:]]*(auth|password).*pam_unix\.so.*[[:space:]]nullok([[:space:]]|$)' /etc/pam.d/*); do
    sed -E '/^[[:space:]]*(auth|password).*pam_unix\.so/ s/[[:space:]]+nullok([[:space:]]|$)/\1/' "$f" \
        | install_file "$f" "$(stat -c %a "$f")"
done
