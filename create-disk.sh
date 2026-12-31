#!/bin/sh
# SPDX-License-Identifier: MIT
# Create a blank settings disk once, beside the launcher.
export PATH="${PATH:-/usr/bin:/bin}:/usr/sbin:/sbin"
set -eu
[ "$#" -eq 0 ] || { echo 'Usage: ./create-disk.sh' >&2; exit 2; }
CDPATH= cd -P -- "$(dirname -- "$0")"
umask 077
disk=local/state.ext4
if [ -L local ] || [ -L "$disk" ] || [ -e "$disk" ]; then
    echo "Refusing to replace $disk or follow a symbolic link." >&2
    exit 1
fi
mkdir -p local
exec 9<local
flock -n 9 || { echo "Cannot lock $disk. Is this router running?" >&2; exit 1; }

# Only format a temporary file. Publish it atomically, without overwriting.
work=$(mktemp -d local/.new-disk.XXXXXX)
cleanup() {
    rm -f -- "$work/new.ext4" "$work/seed/wndr4500-nvram-r14"
    rmdir -- "$work/seed" "$work"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
mkdir "$work/seed"
printf '%s\n' WNDR4500-NVRAM-R14 > "$work/seed/wndr4500-nvram-r14"
truncate -s 32M "$work/new.ext4"
mkfs.ext4 -q -d "$work/seed" "$work/new.ext4"
ln -T "$work/new.ext4" "$disk"
echo "Created $PWD/$disk (32 MiB)."
