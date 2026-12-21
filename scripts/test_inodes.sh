#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

git_status=$(git status --porcelain)
dirty=False
if [[ -n $git_status ]]; then
    dirty=True
fi

log_root=${RT_LOG_ROOT:-docs/cbs-1ms/logs/rt}
mkdir -p "$log_root"
log_dir=$(mktemp -d "$log_root/run-$(date +%Y%m%d-%H%M%S)-XXXXXX")
exec > >(tee "$log_dir/suite.log") 2>&1
printf 'LOG DIR: %s\n' "$log_dir"

run_cpu() {
    local cpus=$1 failed=0
    printf '\n========== QEMU | RT tests | CPUS=%s ==========\n' "$cpus"
    make -s kernel/kernel fs.img || return 1
    # Boot một lần để init tạo /console, rồi mới chụp số inode "before".
    timeout 15 make qemu CPUS="$cpus" </dev/null >/dev/null 2>&1 || true
    printf '\n--- Initial free inodes ---\n'
    python3 scripts/check_inodes.py --cpus "$cpus" --phase before \
        --log-dir "$log_dir" || return 1
    RT_HOST_CHECKED=1 CPUS="$cpus" RT_SUITE_LOG="$log_dir/cpus$cpus.log" RT_SUITE_DIRTY="$dirty" \
        python3 -u test-xv6.py rt_week7 || failed=1
    # QEMU đã đóng. Đo trên cùng ảnh đĩa, kể cả nếu suite báo lỗi.
    python3 scripts/check_inodes.py --cpus "$cpus" --phase after \
        --log-dir "$log_dir" || failed=1
    return "$failed"
}

failed=0
if python3 scripts/test_rt_kernel.py 2>&1 | tee "$log_dir/host.log"; then
    result=PASS
else
    result=FAIL
    failed=1
fi
printf 'HOST KERNEL TESTS: %s\n' "$result" | tee -a "$log_dir/results.txt"

for cpus in 1 4; do
    if run_cpu "$cpus" 2>&1 | tee "$log_dir/cpus$cpus-summary.log"; then
        result=PASS
    else
        result=FAIL
        failed=1
    fi
    printf 'WEEK 7 CPUS=%s: %s\n' "$cpus" "$result" | tee -a "$log_dir/results.txt"
done
if (( failed == 0 )); then
    echo 'WEEK 7 SUITE: PASS' | tee -a "$log_dir/results.txt"
else
    echo 'WEEK 7 SUITE: FAIL' | tee -a "$log_dir/results.txt"
fi
run_regression() {
    local label=$1 log_name=$2 result
    shift 2

    printf '\n[RUN] %s\n' "$label"
    if "$@" >"$log_dir/$log_name" 2>&1; then
        result=PASS
    else
        result=FAIL
        failed=1
    fi

    printf '%s: %s\n' "$label" "$result" | tee -a "$log_dir/results.txt"
}

printf '\n========== xv6 regression tests ==========\n'
if [[ ${SKIP_REGRESSION:-0} == 1 ]]; then
    printf '[SKIP] usertests and grind (SKIP_REGRESSION=1)\n' \
        | tee -a "$log_dir/results.txt"
else
    printf '\n--- usertests | Stock xv6 tests ---\n'
    for cpus in 1 4; do
        run_regression "USERTESTS CPUS=$cpus" "usertests-cpus$cpus.log" \
            env CPUS="$cpus" python3 -u test-xv6.py usertests
    done

    printf '\n--- grind | Concurrent filesystem stress ---\n'
    if GRIND_LOG_DIR="$log_dir" python3 -u scripts/test_grind.py 2>&1 \
        | tee "$log_dir/grind-summary.log"; then
        result=PASS
    else
        result=FAIL
        failed=1
    fi
    printf 'GRIND SUITE: %s\n' "$result" >>"$log_dir/results.txt"
fi

printf '\n========== Final results ==========\n'
cat "$log_dir/results.txt"
if (( failed == 0 )); then
    echo 'MAKE TEST: PASS' | tee -a "$log_dir/results.txt"
else
    echo 'MAKE TEST: FAIL' | tee -a "$log_dir/results.txt"
fi

exit "$failed"
