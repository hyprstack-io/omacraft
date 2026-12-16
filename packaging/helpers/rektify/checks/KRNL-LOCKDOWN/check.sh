. "$REKTIFY_LIB"
f=/sys/kernel/security/lockdown
[ -r "$f" ] || not_applicable "This kernel was built without the lockdown security module."
mode=$(sed -E 's/.*\[([a-z]+)\].*/\1/' "$f")
echo "Lockdown mode: $mode ($(cat "$f"))"
sig=$(cat /sys/module/module/parameters/sig_enforce 2>/dev/null)
echo "Module signature enforcement: ${sig:-unknown}"
unsigned=$(for m in $(awk '{print $1}' /proc/modules); do
    [ -z "$(modinfo -F signer "$m" 2>/dev/null)" ] && echo "$m"
done | sort -u | head -n 10 | tr '\n' ' ')
[ -n "$unsigned" ] && echo "Loaded modules without a signature: $unsigned"
[ "$mode" != none ] && pass "Kernel lockdown is in $mode mode."
fail "Kernel lockdown is off, so root can modify the running kernel."
