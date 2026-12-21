#!/usr/bin/env python3

#
# python script that tests xv6 without having to boot it and type to its shell
#
# ./test-xv6.py usertests  (runs usertests)
# ./test-xv6.py -q usertests (runs the quick tests of usertests)
# ./test-xv6.py crash  (runs the crash tests)
# ./test-xv6.py log (runs the log crash test)

import argparse, os, inspect, re, signal, subprocess, sys, time
from subprocess import run

sys.stdout.reconfigure(line_buffering=True)

parser = argparse.ArgumentParser()
parser.add_argument('testrex', help="test name or regular expression")
parser.add_argument("-q", action='store_true', help="usertests quick")
args = parser.parse_args()

class QEMU(object):

    def __init__(self, reset=False):
        if reset:
            self.build_xv6()
            self.reset_fs()
        q = ["make", "qemu"]
        self.proc = subprocess.Popen(q, stdin=subprocess.PIPE,
                                      stdout=subprocess.PIPE,
                                      stderr=subprocess.STDOUT, start_new_session=True)
        os.set_blocking(self.proc.stdout.fileno(), False)
        self.output = ""
        self.outbytes = bytearray()
        self.reported = 0
        time.sleep(1)

    def reset_fs(self):
        try:
            run(["rm", "-f", "fs.img"], check=True)
            run(["make", "fs.img"], check=True)
        except subprocess.CalledProcessError as e:
            print(f"Command failed with exit code {e.returncode}")

    def build_xv6(self):
        try:
            run(["make", "kernel/kernel"], check=True)
        except subprocess.CalledProcessError as e:
            print(f"Command failed with exit code {e.returncode}")

    def save_output(self):
      try:
        with open("test-xv6.out", "w") as f:
            f.write(self.output)
            f.close()
      except OSError as e:
        print("Provided a bad results path. Error:", e)     
        
    def cmd(self, c):
        if isinstance(c, str):
            c = c.encode('utf-8')
        self.proc.stdin.write(c)
        self.proc.stdin.flush()
        
    def crash(self):
        ps = run(['ps', '-opid', '--no-headers', '--ppid', str(self.proc.pid)], stdout=subprocess.PIPE, encoding='utf8')
        kids = [int(line) for line in ps.stdout.splitlines()]
        if len(kids) == 0:
            print("no qemu")
            sys.exit(1)
        print("kill", kids[0])
        os.kill(kids[0], signal.SIGKILL)

    def stop(self):
        if self.proc.poll() is None:
            os.killpg(self.proc.pid, signal.SIGTERM)
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(self.proc.pid, signal.SIGKILL)
                self.proc.wait()

    def read(self):
        while True:
            try:
                buf = os.read(self.proc.stdout.fileno(), 4096)
            except BlockingIOError:
                break
            if len(buf) == 0:  # qemu exited
                break
            self.outbytes.extend(buf)
        self.output = self.outbytes.decode("utf-8", "replace")

    def lines(self):
        return self.output.splitlines()

    def error(self, *regexps):
        print("FAIL: match failed", regexps)
        self.save_output()
        self.stop()
        sys.exit(1)

    def match(self, *regexps, exit=True):
        found = False
        for line in self.lines():
            if any(re.match(r, line) for r in regexps):
                print(line)
                found = True
        if not found and exit:
            self.error(*regexps)
        return found

    # Print the lines matching regexp that have arrived since the last
    # call.  A trailing partial line is left for the next call, so that
    # each line is printed once, after all of it has been read.
    def progress(self, regexp):
        end = self.output.rfind("\n") + 1
        if end <= self.reported:
            return
        for line in self.output[self.reported:end].splitlines():
            if re.match(regexp, line):
                print(line)
        self.reported = end

    def monitor(self, *regexps, progress="", timeout):
        deadline = time.time() + timeout
        while True:
            time.sleep(1)
            timeleft = deadline - time.time()
            if timeleft < 0:
                self.error(*regexps)
            self.read()
            if progress:
                self.progress(progress)
            if self.match(*regexps, exit=False):
                return

def crash_log():
    q = QEMU(True)
    q.cmd("logstress f0 f1 f2 f3 f4 f5\n")
    time.sleep(2)
    q.crash()
    q.stop()

def recover_log():
    q = QEMU()
    time.sleep(2)
    q.read()
    ok = q.match('^recovering', exit=False)
    if ok:
        q.cmd("ls\n")
        q.monitor('f5', timeout=30)
    q.stop()
    return ok

def forphan():
    q = QEMU(True)
    q.cmd("forphan\n")
    q.monitor('wait', timeout=30)
    q.crash()
    q.stop()

def dorphan():
    q = QEMU(True)
    q.cmd("dorphan\n")
    q.monitor('wait', timeout=30)
    q.crash()
    q.stop()

def recover_orphan():
    q = QEMU()
    q.monitor('^ireclaim', timeout=30)
    q.stop()

def test_log():
    print("Test recovery of log")
    for i in range(20):
        crash_log()
        ok = recover_log()
        if ok:
            print("OK")
            return
        print("log attempt ", i+1)
    print("FAIL")
    sys.exit(1)
    
def test_forphan():
    print("Test recovery of an orphaned file")
    forphan()
    recover_orphan()
    print("OK")

def test_dorphan():
    print("Test recovery of an orphaned file")
    dorphan()
    recover_orphan()
    print("OK")

def test_crash():
    test_log()
    test_forphan()
    test_dorphan()

def test_usertests(test=""):
    timeout = 600
    opt = ""
    if args.q:
        opt = " -q"
        timeout = 300
    elif test != "":
        opt += " " + test
    q = QEMU(True)
    q.cmd("usertests" + opt + "\n")
    q.monitor('^ALL TESTS PASSED', progress='test', timeout=timeout)
    q.stop()

def test_rt_week7():
    run_rt_suite(core_1ms=False)

def test_rt_1ms():
    run_rt_suite(core_1ms=True)

def run_rt_suite(core_1ms):
    from pathlib import Path

    cpus = os.environ.get("CPUS", "3")
    stamp = time.strftime("%Y%m%d-%H%M%S")
    default_log = f"docs/cbs-1ms/logs/rt/run-{stamp}-{os.getpid()}/cpus{cpus}.log"
    log = Path(os.environ.get("RT_SUITE_LOG", default_log))
    print(f"LOG: {log}", flush=True)
    if os.environ.get("RT_HOST_CHECKED") != "1":
        run([sys.executable, "scripts/test_rt_kernel.py"], check=True)
    log.parent.mkdir(parents=True, exist_ok=True)

    admissions = [
        (1, 7, 4, -4),
        (0, 7, 4, 0),
        (0, 10, 6, 0),
        (1, 10, 6, 0),
        (0, 10, 7, -2),
        (1, 10, 7, -2),
        (0, 0, 1, -1),
        (1, 5, 0, -1),
        (1, 5, 6, -1),
        (0, 5, 3, 0),
        (1, 5, 3, 0),
        (1, 2147483647, 16, 0),
    ]

    admission_names = [
        "RM rejects an unschedulable task set",
        "EDF accepts the task set rejected by RM",
        "EDF accepts a task set at 100% utilization",
        "RM accepts a harmonic task set at 100% utilization",
        "EDF rejects utilization above 100%",
        "RM rejects utilization above 100%",
        "EDF rejects a zero period",
        "RM rejects a zero budget",
        "RM rejects a budget greater than the period",
        "EDF accepts equal periods at 100% utilization",
        "RM accepts equal periods at 100% utilization",
        "RM accepts a period of INT_MAX",
    ]

    q = QEMU()

    def wait_for_prompt(offset, timeout, progress=False):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            q.read()
            if progress:
                q.progress(r"^(TIMER:|W4 RUN [0-9]+:|\[(?:PASS|FAIL)\] T(?:2[89]|3[0-3]) \|)")
            output = q.output[offset:]
            if q.proc.poll() is not None or re.search(
                r"(?m)^panic:", output
            ):
                raise RuntimeError(
                    "QEMU stopped before returning to the shell"
                )
            if re.search(r"(?m)^\$ *\Z", output):
                return output
            time.sleep(0.05)
        raise RuntimeError("Timed out waiting for the xv6 shell")

    def section(title):
        print(f"\n--- {title} ---")

    def run_case(label, command, *expected, w4_checks=()):
        print(f"[RUN] {label}", flush=True)
        offset = len(q.output)
        q.reported = offset
        q.cmd(command + "\n")
        try:
            output = wait_for_prompt(offset, timeout=300, progress=True)
        except RuntimeError:
            print(f"[FAIL] {label}")
            raise

        w4_ok = True
        for test_id, name, check in w4_checks:
            results = re.findall(
                rf"(?m)^CHECK {re.escape(check)}: (PASS|FAIL)\r?$", output
            )
            status = "PASS" if results == ["PASS"] * 10 else "FAIL"
            if status == "FAIL":
                w4_ok = False
            print(
                f"[{status}] {test_id} | {name} "
                f"({results.count('PASS')}/10)",
                flush=True,
            )
        if not w4_ok or not all(re.search(pattern, output) for pattern in expected):
            print(f"[FAIL] {label}", flush=True)
            raise RuntimeError(
                f"{label} FAIL ({command}). See {log}"
            )
        print(f"[PASS] {label}", flush=True)
        return output

    def page_snapshot(phase):
        pattern = r"(?m)^PAGE SNAPSHOT: free=(\d+) \[PASS\]"
        output = run_case(f"FREE PAGES {phase.upper()}", "rt_rmtest pages", pattern)
        free = int(re.search(pattern, output).group(1))
        print(f"CPUS={cpus} {phase}: FREE PAGES={free}", flush=True)
        return free

    page_result = ""
    try:
        section("xv6 boot")
        boot_label = "T00 | Boot xv6 and reach the shell prompt"
        print(f"[RUN] {boot_label}", flush=True)
        try:
            wait_for_prompt(0, timeout=120)
        except RuntimeError:
            print(f"[FAIL] {boot_label}", flush=True)
            raise
        print(f"[PASS] {boot_label}", flush=True)

        if not core_1ms:
            section("rt_rmtest pages | Initial free pages")
            pages_before = page_snapshot("before")

        section("rt_admitprobe | Admission control")
        for index, args in enumerate(admissions, start=1):
            command = "rt_admitprobe " + " ".join(map(str, args))
            run_case(
                f"T{index:02} | {admission_names[index - 1]}",
                command,
                r"CHECK B admission: .*\[PASS\]",
                r"CHECK A registration: .*\[PASS\]",
                r"CHECK restore policy: PASS",
            )

        section("rt_w4test | Job lifecycle, budget and deadline misses (10 runs)")
        run_case(
            "RT stress suite (10 runs)",
            "rt_w4test 10",
            r"W4 RESULT: 10/10 PASS",
            r"W4 SUITE: PASS",
            w4_checks=(
                ("T13", "Release jobs on schedule", "release"),
                ("T14", "Consume budget and reach zero", "budget transitions"),
                ("T15", "Complete normal jobs without deadline misses",
                 "normal jobs have zero misses"),
                ("T17", "Record a miss at D+1", "miss occurs after deadline"),
                ("T18", "Carry an unfinished job across a refill",
                 "deadline miss and carry-over"),
                ("T19", "Count each late job once",
                 "two late jobs counted once each"),
            ),
        )

        section("rt_compare | EDF and RM on identical task sets")
        for workload in ("safe", "compare"):
            run_case(
                workload.upper(),
                f"rt_compare {workload}",
                r"WORKLOAD MODE: fixed-blocks",
                r"PAIRED WORKLOAD RESULT: PASS",
            )

        # Check the completed pairs now so T20-T25 precede the syscall tests.
        # The finally block saves the full trace even if a later check fails.
        log.write_text(q.output, encoding="utf-8")
        order_log = log.with_suffix(".order.log")
        with order_log.open("w", encoding="utf-8") as details:
            check = run([sys.executable, "scripts/check_rt_order.py", str(log)],
                        stdout=details, stderr=subprocess.STDOUT)
        for line in order_log.read_text(encoding="utf-8").splitlines():
            if line.startswith(("PAIR ", "[PASS] T", "[FAIL] T")):
                print(line)
        if check.returncode:
            raise RuntimeError(f"Trace validation failed. See {order_log}")

        section("rt_job_smoke | 1 ms timer, job completion and syscall errors")
        run_case(
            "T26 | RT job syscall and error handling",
            "rt_job_smoke",
            r"(?m)^TIMER: ticks=\d+ mean_us=\d+ target_us=1000 \[PASS\]",
            r"RT JOB SMOKE: PASS",
        )

        section("rt_policytest | Scheduling policy changes")
        run_case(
            "T27 | Scheduling policy and error handling",
            "rt_policytest",
            r"POLICY RESULT: 1/1 PASS",
        )

        section("rt_tracetest | Trace control and read errors")
        run_case(
            "Trace syscall error handling",
            "rt_tracetest",
            r"(?m)^\[PASS\] T28 \|",
            r"(?m)^\[PASS\] T29 \|",
            r"(?m)^\[PASS\] T30 \|",
            r"(?m)^\[PASS\] T31 \|",
            r"(?m)^\[PASS\] T32 \|",
            r"(?m)^\[PASS\] T33 \|",
            r"(?m)^TRACE SUITE: PASS\r?$",
        )

        section("rttest | Registration and resource cleanup")
        run_case("T34 | Registration, retry, fork, exit and kill",
                 "rttest", r"RT SYSCALL SUITE: PASS")

        if core_1ms:
            print(f"1 ms core CPUS={cpus}: PASS (T00-T34)")
            return

        section("rt_edftest | Earliest Deadline First")
        run_case("T35 | EDF order, PID tie-break, fallback and preemption",
                 "rt_edftest", r"EDF RESULT: 1/1 PASS")

        section("rt_rmtest | Rate Monotonic")
        run_case("T36 | RM order and PID tie-break",
                 "rt_rmtest", r"RM RESULT: 1/1 PASS")

        section("Resource checks | Free pages and inodes")
        pages_after = page_snapshot("after")
        pages_ok = pages_after >= pages_before
        page_result = (
            f"FREE PAGES CPUS={cpus}: before={pages_before} after={pages_after} "
            f"[{'PASS' if pages_ok else 'FAIL'}]"
        )
        print(page_result, flush=True)
        if not pages_ok:
            raise RuntimeError(f"Free pages decreased during Week 7 suite. See {log}")
    finally:
        q.read()
        if q.proc.poll() is None:
            try:
                q.cmd(b"\x01x")
                q.proc.wait(timeout=5)
            except (BrokenPipeError, subprocess.TimeoutExpired):
                q.stop()
        q.read()
        commit = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
        dirty = os.environ.get("RT_SUITE_DIRTY")
        if dirty is None:
            status = subprocess.check_output(["git", "status", "--porcelain"], text=True)
            dirty = str(bool(status))
        metadata = f"COMMIT={commit} DIRTY={dirty} CPUS={cpus}\n"
        resource_summary = f"\n{page_result}\n" if page_result else ""
        log.write_text(metadata + q.output + resource_summary, encoding="utf-8")

def test_rt_cbs():
    from pathlib import Path

    cpus = os.environ.get("CPUS", "3")
    log = Path(os.environ.get("CBS_LOG", f"docs/cbs-1ms/logs/cbs/cpus{cpus}.log"))
    commit = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    dirty = bool(subprocess.check_output(["git", "status", "--porcelain"], text=True))
    log.parent.mkdir(parents=True, exist_ok=True)
    q = QEMU()
    try:
        q.monitor(r"^\$ ", timeout=60)
        q.reported = len(q.output)
        q.cmd("rt_cbstest\n")
        q.monitor(r"^CBS RESULT: \d+/\d+ (PASS|FAIL)$",
                  progress=r"^CBS (admission|sleep/wakeup|RUN|two servers)", timeout=120)
        expected = {"CBS sleep/wakeup: PASS", "CBS two servers: 10/10 PASS",
                    "CBS RESULT: 10/10 PASS"}
        if not expected.issubset(q.lines()):
            raise RuntimeError(f"CBS failed on CPUS={cpus}. See {log}")
    finally:
        q.stop()
        q.read()
        log.write_text(f"COMMIT={commit} DIRTY={dirty} CPUS={cpus}\n" + q.output,
                       encoding="utf-8")


def main():
    rex = r'%s' % args.testrex
    funcs = [(obj,name) for name,obj in inspect.getmembers(sys.modules[__name__]) 
                     if (inspect.isfunction(obj) and 
                         name.startswith('test'))]
    none = True
    for (f,n) in funcs:
        if re.search(rex, n):
            none = False
            f()
    if none:
        test_usertests(test=args.testrex)

main()
