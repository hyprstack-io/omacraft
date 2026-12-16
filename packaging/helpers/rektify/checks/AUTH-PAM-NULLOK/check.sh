. "$REKTIFY_LIB"
hits=$(grep -lE '^[[:space:]]*(auth|password).*pam_unix\.so.*[[:space:]]nullok([[:space:]]|$)' /etc/pam.d/* 2>/dev/null)
[ -z "$hits" ] && pass "No PAM service accepts empty passwords."
for f in $hits; do echo "$f accepts empty passwords (nullok)"; done
fail
