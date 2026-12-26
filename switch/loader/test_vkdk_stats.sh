#!/usr/bin/env bash
# Inspect Switch objects without building the shader compiler or linking an NRO.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
vkdk=$(cd "${1:?expected a prepared loader directory}/vkdk" && pwd)
devkit=${DEVKITPRO:-/opt/devkitpro}
tool="$devkit/devkitA64/bin/aarch64-none-elf"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"

check_symbol() {
    local present=0
    if grep -qw "$2" "$1.sym"; then present=1; fi
    if [[ $present != "$3" ]]; then
        echo "VKDK_STATS=$stats, unexpected $2 presence in $1.o (expected $3)" >&2
        exit 1
    fi
}

for stats in 0 1; do
    "$tool-g++" -std=gnu++17 -O2 -mtp=soft -D__SWITCH__ -DVK_USE_64_BIT_PTR_DEFINES=1 \
        -DVKDK_STATS="$stats" -I"$devkit/libnx/include" -I"$vkdk/include" \
        -I"$vkdk/vulkan-headers/include" -I"$here" -c "$vkdk"/src/vkdk_{cmd,core,wsi}.cpp
    for obj in vkdk_cmd vkdk_core vkdk_wsi; do
        "$tool-nm" -C "$obj.o" >"$obj.sym"
    done
    for stat in g_draws g_uboBinds g_submits g_gpuBusyNs vkdkTakeStats vkdkGpuBusyTotalNs; do
        check_symbol vkdk_cmd "$stat" "$stats"
    done
    check_symbol vkdk_core g_fenceWaitNs "$stats"
    check_symbol vkdk_wsi g_acquireNs "$stats"
    # The device creates passive timestamp lists. Vulkan timestamp queries
    # and synchronization are part of the application in both configurations.
    check_symbol vkdk_core dkCmdBufReportCounter "$stats"
    for call in dkCmdBufReportCounter dkQueueWaitFence dkQueueSignalFence dkQueueSubmitCommands dkQueueFlush; do
        check_symbol vkdk_cmd "$call" 1
    done
    check_symbol vkdk_core dkFenceWait 1
    check_symbol vkdk_wsi dkSwapchainAcquireImage 1
done
