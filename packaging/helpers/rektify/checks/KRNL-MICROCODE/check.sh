. "$REKTIFY_LIB"
vendor=$(awk -F': ' '/^vendor_id/ { print $2; exit }' /proc/cpuinfo)
case $vendor in
    GenuineIntel) pkg=intel-ucode ;;
    AuthenticAMD) pkg=amd-ucode ;;
    *) not_applicable "CPU vendor '$vendor' has no microcode package." ;;
esac
echo "CPU vendor: $vendor"
installed $pkg && pass "$pkg is installed ($(pacman -Q $pkg))" || fail "$pkg is not installed."
