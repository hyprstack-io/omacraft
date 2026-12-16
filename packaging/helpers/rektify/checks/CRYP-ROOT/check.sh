. "$REKTIFY_LIB"
source=$(findmnt -n -o SOURCE / | sed 's/\[.*//')
echo "Root filesystem: $source"
lsblk -s -n -o NAME,TYPE "$source" 2>/dev/null
on_encrypted_device / && pass "/ is on an encrypted device." || fail "/ is not on an encrypted device."
