. "$REKTIFY_LIB"
if [ -z "$(ls /sys/class/iommu 2>/dev/null)" ]; then
    echo "No IOMMU is active, so kernel parameters alone won't help. Turn on VT-d or AMD-Vi in the firmware setup first."
    exit 1
fi
params=(iommu.passthrough=0 iommu.strict=1)
grep -q GenuineIntel /proc/cpuinfo && params+=(intel_iommu=on)
add_kernel_params "${params[@]}"
