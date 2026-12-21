"""Run from the repository root with python3 and pexpect installed."""
from datetime import datetime
from pathlib import Path
import subprocess
import sys

import pexpect


def run_pair(cpus, log):
    with log.open("w") as capture:
        guest = pexpect.spawn("make", ["-s", "qemu", f"CPUS={cpus}"],
                              encoding="utf-8", timeout=120, echo=False)
        try:
            guest.expect_exact("$ ")
            for workload in ("safe", "compare"):
                guest.sendline(f"rt_compare {workload}")
                guest.expect_exact("$ ")
                capture.write(guest.before)
        finally:
            guest.send("\x01x")
            guest.close(force=True)
    with log.with_suffix(".order.log").open("w") as result:
        return subprocess.run([sys.executable, "scripts/check_rt_order.py", log],
                              stdout=result, stderr=subprocess.STDOUT).returncode == 0


def main():
    subprocess.run(["make", "kernel/kernel", "fs.img"], check=True)
    out = Path(__file__).resolve().parent / datetime.now().strftime("run-%Y%m%d-%H%M%S")
    out.mkdir()
    print(out, flush=True)
    failed = False
    with (out / "results.txt").open("w", buffering=1) as result:
        for cpus in (1, 4):
            for n in range(1, 11):
                log = out / f"cpus{cpus}-{n:02d}.log"
                try:
                    ok = run_pair(cpus, log)
                except (pexpect.EOF, pexpect.TIMEOUT) as error:
                    with log.open("a") as capture:
                        capture.write(str(error))
                    ok = False
                line = f"CPUS={cpus} round={n:02d} {'PASS' if ok else 'FAIL'}"
                print(line, flush=True)
                print(line, file=result)
                failed |= not ok
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
