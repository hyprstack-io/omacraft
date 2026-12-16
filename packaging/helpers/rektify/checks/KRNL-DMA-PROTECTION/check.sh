. "$REKTIFY_LIB"
bad=0
units=$(ls /sys/class/iommu 2>/dev/null | tr '\n' ' ')
if [ -z "$units" ]; then
    echo "[FAIL] No IOMMU is active. Turn on VT-d (Intel) or AMD-Vi/IOMMU in the firmware setup."
    bad=1
else
    echo "[ok]   IOMMU units: $units"
    declare -A types=()
    for t in /sys/kernel/iommu_groups/*/type; do
        [ -r "$t" ] && types[$(cat "$t")]=$(( ${types[$(cat "$t")]:-0} + 1 ))
    done
    for t in "${!types[@]}"; do
        case $t in
            DMA)      echo "[ok]   ${types[$t]} device group(s) translated with strict invalidation" ;;
            DMA-FQ)   echo "[FAIL] ${types[$t]} device group(s) use lazy invalidation (add iommu.strict=1)"; bad=1 ;;
            identity) echo "[FAIL] ${types[$t]} device group(s) bypass the IOMMU in passthrough mode"; bad=1 ;;
            *)        echo "[ok]   ${types[$t]} device group(s) of type $t" ;;
        esac
    done
fi
for d in /sys/bus/thunderbolt/devices/domain*; do
    [ -e "$d" ] || continue
    prot=$(cat "$d/iommu_dma_protection" 2>/dev/null)
    sec=$(cat "$d/security" 2>/dev/null)
    if [ "$prot" = 1 ]; then echo "[ok]   $(basename "$d"): Thunderbolt DMA protection is on"
    elif [ "$sec" = user ] || [ "$sec" = secure ]; then echo "[ok]   $(basename "$d"): devices need approval ($sec)"
    else echo "[FAIL] $(basename "$d"): no DMA protection, and devices connect without approval ($sec)"; bad=1; fi
done
[ $bad = 0 ] && pass || fail
