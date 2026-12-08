#!/usr/bin/env bash
set -euo pipefail
trap 'echo "INODE SUITE: FAIL" >&2' ERR

# Đặt file này trong scripts/ của dự án xv6.
cd "$(dirname "${BASH_SOURCE[0]}")/.."

mkdir -p docs/week7/logs

for cpus in 1 4; do
    echo "Checking free inodes: CPUS=$cpus"
    make fs.img
    python3 scripts/check_inodes.py --cpus "$cpus" --phase before
    CPUS="$cpus" python3 -u test-xv6.py rt_week7
    python3 scripts/check_inodes.py --cpus "$cpus" --phase after
done

echo "INODE SUITE: PASS"