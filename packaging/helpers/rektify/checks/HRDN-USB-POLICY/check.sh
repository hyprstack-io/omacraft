. "$REKTIFY_LIB"
if systemctl is-active --quiet usbguard.service; then
    pass "USBGuard is running; new USB devices must be allowed by its policy."
fi
installed usbguard && fail "USBGuard is installed but not running."
fail "Any USB device is accepted as soon as it's plugged in."
