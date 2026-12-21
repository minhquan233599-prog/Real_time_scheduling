#!/usr/bin/env python3
"""Compare pipe ping-pong throughput on stock and RT xv6 using one or four QEMU CPU."""

import argparse
import csv
from io import BytesIO
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import tarfile
import tempfile
import time

import matplotlib
import pexpect

matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parents[1]
STOCK = "48e7bac1394540effc70e0ca2ac0d1ff11c56e17"
REPETITIONS = 6


def prepare(ref, directory):
    revision = subprocess.check_output(
        ["git", "rev-parse", "--verify", f"{ref}^{{commit}}"], cwd=ROOT, text=True
    ).strip()
    archive = subprocess.check_output(["git", "archive", revision], cwd=ROOT)
    with tarfile.open(fileobj=BytesIO(archive)) as source:
        source.extractall(directory, filter="data")

    shutil.copyfile(ROOT / "tests/sched_pingpong.c", directory / "user/sched_pingpong.c")
    with (directory / "Makefile").open("a") as makefile:
        makefile.write("\nUPROGS += user/_sched_pingpong\nfs.img: user/_sched_pingpong\n")
    built = subprocess.run(
        ["make", "-j4", "kernel/kernel", "fs.img"],
        cwd=directory, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
    )
    if built.returncode:
        raise RuntimeError(f"Build failed for {revision}\n{built.stdout}")
    return revision


def measure(directory, cpus):
    guest = pexpect.spawn(
        "make", ["qemu", f"CPUS={cpus}"], cwd=str(directory), encoding="utf-8", timeout=90
    )
    guest.delaybeforesend = None
    try:
        guest.expect(r"(?m)^\$ ")
        guest.sendline("sched_pingpong")
        guest.expect(r"PINGPONG READY\r?\n")
        started = time.perf_counter_ns()
        guest.sendline("go")
        guest.expect(r"PINGPONG DONE rounds=(\d+) guest_ticks=(\d+)\r?\n")
        elapsed = (time.perf_counter_ns() - started) / 1_000_000_000
        rounds, ticks = map(int, guest.match.groups())
        guest.sendcontrol("a")
        guest.send("x")
        guest.expect(pexpect.EOF)
        return rounds, ticks, elapsed
    except (pexpect.EOF, pexpect.TIMEOUT) as error:
        raise RuntimeError(f"Guest benchmark failed in {directory}: {guest.before}") from error
    finally:
        guest.close(force=True)


def plot(rows, destination):
    labels = ["xv6 gốc", "Bản bắt buộc"]
    fig, axis = plt.subplots(figsize=(7, 4.2), layout="constrained")
    for position, variant in enumerate(("stock", "mandatory")):
        values = [row["rounds_per_s"] / 1000 for row in rows if row["variant"] == variant]
        average = statistics.mean(values)
        spread = statistics.stdev(values)
        x_values = [position + (i - (len(values) - 1) / 2) * 0.045
                    for i in range(len(values))]
        axis.scatter(x_values, values, s=25, color="#3274a1", zorder=3)
        axis.errorbar(position, average, yerr=spread, fmt="D", capsize=6,
                      color="#bf531f", zorder=4)
    axis.set_xticks(range(len(labels)), labels)
    axis.set_xlim(-0.4, 1.4)
    axis.set_ylim(bottom=0)
    axis.set_ylabel("Nghìn lượt gửi–nhận / giây")
    cpus = rows[0]["cpus"]
    axis.set_title(f"Pipe ping-pong trên QEMU với {cpus} CPU"
)
    axis.set_xlabel("Mỗi chấm là một lượt đo. Hình thoi và vạch là trung bình ± SD.",
                    fontsize=9)
    axis.grid(axis="y", alpha=0.25)
    fig.savefig(destination)
    plt.close(fig)
    svg = destination.read_text(encoding="utf-8")
    destination.write_text(
        "\n".join(line.rstrip() for line in svg.splitlines()) + "\n",
        encoding="utf-8",
    )

def analyze_pairs(rows):
    pairs = {}

    for row in rows:
        pair_id = row["pair"]
        variant = row["variant"]

        if pair_id not in pairs:
            pairs[pair_id] = {}

        pairs[pair_id][variant] = row["rounds_per_s"]

    reductions = []
    slower_count = 0

    print("\nPAIRED COMPARISON")

    for pair_id in sorted(pairs):
        stock = pairs[pair_id]["stock"]
        modified = pairs[pair_id]["mandatory"]

        reduction = (stock - modified) / stock * 100
        reductions.append(reduction)

        if modified < stock:
            slower_count += 1

        print(
            f"Pair {pair_id}: "
            f"stock={stock:.2f}, "
            f"modified={modified:.2f}, "
            f"reduction={reduction:.2f}%"
        )

    mean_reduction = statistics.mean(reductions)
    sd_reduction = statistics.stdev(reductions)

    print("\nPAIRED SUMMARY")
    print(f"Mean reduction: {mean_reduction:.2f}%")
    print(f"Sample SD: {sd_reduction:.2f} percentage points")
    print(f"Minimum reduction: {min(reductions):.2f}%")
    print(f"Maximum reduction: {max(reductions):.2f}%")
    print(f"Modified slower: {slower_count}/{len(reductions)}")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stock", default=STOCK)
    parser.add_argument("--candidate", default="HEAD")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--cpus", type=int, choices=(1, 4), default=1)
    args = parser.parse_args()

    variants = ("stock", "mandatory")
    rows = []
    qemu = subprocess.check_output(["qemu-system-riscv64", "--version"], text=True)
    qemu = qemu.splitlines()[0]
    with tempfile.TemporaryDirectory(prefix="xv6-pipe-bench-") as temp:
        directories = {name: Path(temp) / name for name in variants}
        for directory in directories.values():
            directory.mkdir()
        revisions = {
            name: prepare(ref, directories[name])
            for name, ref in zip(variants, (args.stock, args.candidate))
        }

        for name in variants:
            measure(directories[name], args.cpus)  # Warm up QEMU before measuring.

        for pair in range(1, REPETITIONS + 1):
            order = variants if pair % 2 else tuple(reversed(variants))
            for name in order:
                rounds, ticks, seconds = measure(directories[name], args.cpus)
                rows.append(dict(pair=pair, variant=name, revision=revisions[name],
                                 cpus=args.cpus, qemu=qemu, rounds=rounds, guest_ticks=ticks,
                                 host_seconds=seconds, rounds_per_s=rounds / seconds))
                print(f"Pair {pair}, {name}: {rounds / seconds:,.0f} rounds/s", flush=True)

    args.out.mkdir(parents=True, exist_ok=True)
    with (args.out / "stock-pipe-samples.csv").open("w", newline="") as output:
        writer = csv.DictWriter(output, fieldnames=rows[0], lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    plot(rows, args.out / "stock-pipe-comparison.svg")

    for name in variants:
        values = [row["rounds_per_s"] for row in rows if row["variant"] == name]
        print(f"{name}: mean={statistics.mean(values):,.0f}, "
              f"sample SD={statistics.stdev(values):,.0f} rounds/s")
    analyze_pairs(rows)

if __name__ == "__main__":
    main()
