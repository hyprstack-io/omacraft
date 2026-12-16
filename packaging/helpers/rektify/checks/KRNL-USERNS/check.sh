. "$REKTIFY_LIB"
if have=$(sysctl -n kernel.unprivileged_userns_clone 2>/dev/null); then
    echo "kernel.unprivileged_userns_clone = $have"
    [ "$have" = 0 ] && pass "Unprivileged users cannot create user namespaces."
fi
max=$(sysctl -n user.max_user_namespaces 2>/dev/null)
echo "user.max_user_namespaces = ${max:-unknown}"
[ "$max" = 0 ] && pass "Unprivileged users cannot create user namespaces."
fail "Any program can create user namespaces. Browsers, Flatpak, and Steam rely on this for their sandboxes, so leaving it on is normal for a desktop."
