. "$REKTIFY_LIB"
if grep -qE '^[[:space:]]*-?password[[:space:]].*pam_pwquality\.so' /etc/pam.d/passwd /etc/pam.d/system-auth 2>/dev/null; then
    pass "pam_pwquality is in the password stack."
fi
fail "Neither /etc/pam.d/passwd nor /etc/pam.d/system-auth runs pam_pwquality."
