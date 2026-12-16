. "$REKTIFY_LIB"
if systemctl is-active --quiet ufw.service; then
    needs_root
    status=$(ufw status verbose 2>&1)
    echo "$status" | head -n 4
    if echo "$status" | grep -q '^Status: active' && echo "$status" | grep -qE 'Default: (deny|reject) \(incoming\)'; then
        pass
    fi
    fail "ufw is running but not active with default-deny incoming."
fi
if systemctl is-active --quiet firewalld.service; then
    pass "firewalld is active (zone policy: $(firewall-cmd --get-default-zone 2>/dev/null))."
fi
if has nft; then
    needs_root
    if nft list ruleset 2>/dev/null | grep -qE 'hook input .*policy (drop|reject)'; then
        echo "nftables has an input chain with policy drop:"
        nft list ruleset | grep -E 'hook input' | sed 's/^[[:space:]]*/  /'
        pass
    fi
fi
fail "No active firewall with a default-deny input policy was found."
