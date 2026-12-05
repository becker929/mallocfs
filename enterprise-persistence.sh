#!/bin/sh
# Enterprise Persistence Tier for mallocfs.
# "Everything in RAM? At today's prices?" -- fine. We lie to malloc instead.
#
# Usage: sudo ./enterprise-persistence.sh [size, default 100G] [swapfile path]
# Undo:  sudo swapoff /mallocfs.swap && sudo rm /mallocfs.swap
set -eu

SIZE="${1:-100G}"
SWAP="${2:-/mallocfs.swap}"

[ "$(id -u)" -eq 0 ] || { echo "run as root (storage engineers have root)"; exit 1; }
[ -e "$SWAP" ] && { echo "$SWAP already exists; refusing to overwrite"; exit 1; }

echo "Provisioning $SIZE of cloud-native RAM at $SWAP ..."
fallocate -l "$SIZE" "$SWAP" 2>/dev/null || {
    # btrfs/zfs users: you chose this life
    echo "fallocate failed; this filesystem does not support swapfiles that way"; exit 1;
}
chmod 600 "$SWAP"
mkswap "$SWAP" >/dev/null
swapon "$SWAP"

# Let malloc(50_000_000_000) succeed on vibes.
sysctl -q vm.overcommit_memory=1
# Tell the kernel our pages love the disk.
sysctl -q vm.swappiness=100

echo "Done. You have reinvented ext4 with worse latency and zero crash recovery."
swapon --show
