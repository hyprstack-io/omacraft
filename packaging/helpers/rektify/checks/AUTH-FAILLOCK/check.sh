. "$REKTIFY_LIB"
grep -qE '^[[:space:]]*auth.*pam_faillock\.so' /etc/pam.d/system-auth || fail "pam_faillock is not used in /etc/pam.d/system-auth."
deny=$(grep -oE 'pam_faillock\.so.*deny=[0-9]+' /etc/pam.d/system-auth | grep -oE 'deny=[0-9]+' | head -n 1 | cut -d= -f2)
if [ -n "$deny" ]; then echo "system-auth sets deny=$deny"
else
    deny=$(awk -F= '$1 ~ /^[[:space:]]*deny[[:space:]]*$/ { gsub(/[[:space:]]/, "", $2); print $2 }' /etc/security/faillock.conf | tail -n 1)
    deny=${deny:-3}
    echo "faillock.conf sets deny=$deny"
fi
[ "$deny" -ge 1 ] && [ "$deny" -le 10 ] && pass "Accounts lock after $deny failed attempts."
fail "deny=$deny (0 disables the lockout; more than 10 allows too many guesses)."
