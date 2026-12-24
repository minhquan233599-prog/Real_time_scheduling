#!/usr/bin/env python3
"""Vẽ Gantt EDF/RM và CBS từ các mẫu tick của xv6."""
import argparse
import html
from pathlib import Path
from typing import NamedTuple

from check_rt_order import (
    BUDGET0, COMPLETE, DISPATCH, NORMAL, REFILL, RELEASE, TICK,
    check_pairs, load_runs, witness,
)


def svg_start(width, height, group_attributes):
    return [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
        f'viewBox="0 0 {width} {height}">',
        '<rect width="100%" height="100%" fill="white"/>',
        f'<g font-family="sans-serif"{group_attributes}>',
    ]


def tick_cell(x, y, width, height, color, title=""):
    rect = (f'<rect x="{x:.2f}" y="{y}" width="{width:.2f}" '
            f'height="{height}" fill="{color}"')
    if title:
        return f"{rect}><title>{title}</title></rect>"
    return f"{rect}/>"


def write_svg(path, elements, newline=""):
    path.write_text("\n".join([*elements, "</g></svg>"]) + newline, encoding="utf-8")


def draw(run, path):
    # Tick là mẫu tại cuối khoảng, không chứng minh tiến trình chạy trọn khoảng đó.
    events = run["events"]
    origin = min(e["release"] for e in events if e["type"] == RELEASE)
    tasks = {pid: name for name, pid in run["pids"].items()}
    rows = [e for e in events if e["type"] != NORMAL and e["job"] <= run["jobs"]]
    end = max(e["tick"] for e in rows) - origin + 1
    width, left, right = 1200, 95, 30
    scale = (width - left - right) / max(end, 1)
    colors = {"A": "#2563eb", "B": "#d97706", "C": "#059669"}
    y = {"A": 100, "B": 170, "C": 240}
    policy = run["policy"].upper()
    taskset = run["taskset"].upper()
    input_hash = html.escape(run["input_hash"])
    event_names = {
        RELEASE: "Phát hành job",
        TICK: "Mẫu chạy CPU",
        COMPLETE: "Hoàn thành job",
    }

    def x(t):
        return left + (t - origin) * scale
    out = svg_start(width, 365, ' font-size="13" fill="#172033"')
    out += [f'<text x="25" y="28" font-size="20">xv6 · Lịch chạy {policy} · {taskset}</text>',
           f'<text x="25" y="50">Trục ngang: tick của kernel · Mốc 0: lần phát hành đầu tiên · Mã đầu vào: {input_hash}</text>']
    for name in "ABC":
        out += [f'<text x="20" y="{y[name] + 17}">Tác vụ {name}</text>',
                f'<line x1="{left}" y1="{y[name] + 30}" x2="{width-right}" y2="{y[name]+30}" stroke="#cbd5e1"/>']
    step = max(1, (end + 11) // 12)
    for t in range(0, end + 1, step):
        xpos = left + t * scale
        out += [f'<line x1="{xpos:.2f}" y1="75" x2="{xpos:.2f}" y2="285" stroke="#e2e8f0"/>',
                f'<text x="{xpos:.2f}" y="307" text-anchor="middle">{t}</text>']
    for e in rows:
        event = e["type"]
        if event not in event_names:
            continue
        name = tasks[e["pid"]]
        ypos = y[name]
        label = html.escape(
            f'{name}{e["job"]} · {event_names[event]} · t={e["tick"] - origin}'
            f' · Ngân sách CPU còn lại: {e["remaining"]} tick'
        )
        if event == TICK:
            xpos = x(e["tick"] - 1)
            out.append(tick_cell(xpos, ypos, scale, 28, colors[name], label))
        else:
            color = "#111827" if event == RELEASE else "#dc2626"
            xpos = x(e["tick"])
            out.append(f'<line x1="{xpos:.2f}" y1="{ypos-7}" x2="{xpos:.2f}" y2="{ypos+33}" stroke="{color}" stroke-width="2"><title>{label}</title></line>')
    if taskset == "COMPARE":
        name, job, tick = witness(run, report=False)
        xpos = x(tick)
        reason = "ưu tiên hạn chót sớm" if policy == "EDF" else "ưu tiên chu kỳ ngắn"
        label = f"t={tick - origin} · {policy} chọn {name}{job} ({reason})"
        # Đặt nhãn về phía có nhiều chỗ trống hơn.
        offset, anchor = (6, "start") if xpos < width / 2 else (-6, "end")
        out += [
            f'<line x1="{xpos:.2f}" y1="75" x2="{xpos:.2f}" y2="285" '
            'stroke="#7c3aed" stroke-width="2" stroke-dasharray="5 4"/>',
            f'<text x="{xpos + offset:.2f}" y="70" text-anchor="{anchor}" fill="#7c3aed">'
            f'{html.escape(label)}</text>',
        ]

    out += ['<text x="25" y="335">Ô màu: mẫu chạy CPU · Vạch đen: phát hành job · Vạch đỏ: hoàn thành job</text>',
            '<text x="25" y="355">Ô [t−1, t) biểu diễn mẫu tại tick t. Khoảng trắng có thể chứa hoạt động CPU chưa được biểu diễn.</text>']
    write_svg(path, out)


class CbsEvent(NamedTuple):
    seq: int
    task: str
    kind: int
    tick: int
    deadline: int
    remaining: int


def load_cbs_trace(path):
    text = path.read_text(encoding="utf-8")
    if "CBS RESULT: 10/10 PASS" not in text.splitlines():
        raise ValueError(f"{path}: chưa có kết quả CBS 10/10 PASS")
    tick_us = 100000  # Historical CBS logs from the 100 ms branch.
    rows = []
    for line in text.splitlines():
        if line.startswith("CBS TICK_US: "):
            tick_us = int(line.split(": ", 1)[1])
        if line.startswith("CBS CSV,"):
            _, seq, task, kind, tick, deadline, remaining = line.split(",")
            rows.append(CbsEvent(int(seq), task, int(kind), int(tick),
                              int(deadline), int(remaining)))
    if not rows:
        raise ValueError(f"{path}: chưa có trace CSV. Chạy lại make test-cbs.")
    if tick_us <= 0:
        raise ValueError(f"{path}: thời lượng tick không hợp lệ")
    return rows, tick_us


def draw_cbs(rows, tick_us, cpus, source, output):
    def first(task, kind, after=-1):
        return next((e for e in rows if e.task == task and
                     e.kind == kind and e.seq > after), None)

    depleted = first("A", BUDGET0)
    if depleted is None:
        raise ValueError(f"{source}: thiếu sự kiện CBS hết budget")
    dispatched = first("B", DISPATCH, depleted.seq)
    completed = first("B", COMPLETE, depleted.seq)
    refill = first("A", REFILL, depleted.seq)
    if (not dispatched or not completed or not refill or
            not depleted.seq < dispatched.seq < completed.seq < refill.seq or
            completed.tick > completed.deadline or refill.tick != depleted.deadline):
        raise ValueError(f"{source}: trace thiếu thứ tự sự kiện cách ly CBS")

    origin = min(e.tick for e in rows if e.kind == RELEASE)
    end = max(completed.deadline, refill.tick + 1)
    left, right = 155, 930
    span = end - origin
    step = (right - left) / span
    # Round up to a 1/2/5/10 interval with at most ten labelled divisions.
    minimum = (span + 9) // 10
    magnitude = 10 ** (len(str(minimum)) - 1)
    tick_spacing = next(n * magnitude for n in (1, 2, 5, 10)
                        if n * magnitude >= minimum)
    lanes = {"A": 132, "B": 206}
    colors = {"A": "#1d4ed8", "B": "#047857"}

    def x(tick):
        return left + (tick - origin) * step

    def label(xpos, ypos, content, size=14, color="#172033"):
        return (f'<text x="{xpos:.2f}" y="{ypos}" font-size="{size}" '
                f'fill="{color}">{html.escape(content)}</text>')

    out = svg_start(980, 408, "")
    out += [
        label(25, 34, f"xv6 · Cách ly CPU bằng hard CBS · CPUS={cpus}", 23),
        label(25, 59, f"Vòng kiểm thử 1 · CPU 0 · 1 tick = {tick_us / 1000:g} ms danh định · {source.parent.name}"),
        label(25, 148, "A · Server CBS", color=colors["A"]),
        label(25, 222, "B · Tác vụ EDF", color=colors["B"]),
    ]
    for offset in range(0, span + 1, tick_spacing):
        xpos = x(origin + offset)
        out.append(f'<line x1="{xpos:.2f}" y1="95" x2="{xpos:.2f}" y2="240" stroke="#e2e8f0"/>')
        out.append(f'<text x="{xpos:.2f}" y="261" text-anchor="middle" '
                   f'font-size="14" fill="#172033">{offset}</text>')
    out.append(label(left, 280, "Thời gian kể từ lần phát hành đầu tiên (tick)", 12))
    for y in lanes.values():
        out.append(f'<rect x="{left}" y="{y}" width="{right-left}" height="22" fill="#f1f5f9"/>')

    pending = None
    for event in rows:
        if event.task == "A" and event.kind == BUDGET0:
            pending = event.tick
        elif event.task == "A" and event.kind == REFILL and pending is not None:
            if pending < end:
                out.append(f'<rect x="{x(pending):.2f}" y="{lanes["A"]}" '
                           f'width="{x(min(event.tick, end))-x(pending):.2f}" '
                           'height="22" fill="#ddd6fe"><title>CBS bị chặn</title></rect>')
            pending = None
    for event in rows:
        if event.kind == TICK and origin < event.tick <= end:
            if event.task == "B" and event.seq > completed.seq:
                continue
            out.append(tick_cell(x(event.tick - 1), lanes[event.task], step,
                                 22, colors[event.task]))

    purple = "#6d28d9"
    for event, caption in ((depleted, "A hết budget"), (refill, "A nạp lại budget")):
        xpos = x(event.tick)
        out.append(f'<line x1="{xpos:.2f}" y1="112" x2="{xpos:.2f}" y2="162" '
                   f'stroke="{purple}" stroke-width="2"/>')
        out.append(label(xpos + 5, 108, f"{caption} · t={event.tick - origin}", color=purple))
    peer_x = x(dispatched.tick)
    out.append(f'<circle cx="{peer_x:.2f}" cy="211" r="4" fill="{colors["B"]}"/>')
    out.append(f'<path d="M {x(completed.tick):.2f} 215 l 6 6 l -6 6 l -6 -6 Z" fill="#b91c1c"/>')
    out.append(label(peer_x + 10, 192, "B được chọn và hoàn thành" if dispatched.tick == completed.tick else "B được chọn",
                     color=colors["B"]))
    if dispatched.tick != completed.tick:
        out.append(label(x(completed.tick) + 8, 239, "B hoàn thành", color="#b91c1c"))
    deadline_x = x(completed.deadline)
    out.append(f'<line x1="{deadline_x:.2f}" y1="194" x2="{deadline_x:.2f}" y2="235" '
               'stroke="#b91c1c" stroke-dasharray="4 3"/>')
    out.append(label(deadline_x - 90, 188, "Hạn chót B", color="#b91c1c"))
    out.extend([
        label(25, 296, "Ô xanh: mẫu trừ budget · Nền tím: CBS bị chặn · Chấm tròn: EDF chọn B · Hình thoi: B hoàn thành"),
        label(25, 324, f"B chạy tại t={dispatched.tick-origin}, hoàn thành tại t={completed.tick-origin}, "
              f"hạn chót t={completed.deadline-origin}."),
        label(25, 352, "Một tác vụ có thể bắt đầu và hoàn thành giữa hai tick, nên B có thể không hiện ô trừ budget."),
        label(25, 380, "Mốc 0 là lần phát hành đầu tiên. Ô màu biểu diễn mẫu tại tick, không phải thời lượng CPU chính xác."),
    ])
    write_svg(output, out, newline="\n")



def plot_cbs(log_dir, output):
    root = Path("docs/cbs-1ms")
    candidates = ([log_dir] if log_dir else
                  sorted((root / "logs/cbs").glob("run-*"), reverse=True))
    for folder in candidates:
        try:
            traces = {cpu: load_cbs_trace(folder / f"cpus{cpu}.log") for cpu in (1, 4)}
        except (OSError, ValueError):
            if log_dir:
                raise
            continue
        out = output or root / "gantt/cbs" / folder.name
        out.mkdir(parents=True, exist_ok=True)
        for cpu, (rows, tick_us) in traces.items():
            path = out / f"cpus{cpu}.svg"
            draw_cbs(rows, tick_us, cpu, folder / f"cpus{cpu}.log", path)
            print(f"CBS GANTT: {path}")
        return
    raise ValueError("Chưa có lượt PASS chứa trace trên cả hai cấu hình. Chạy make test-cbs trước.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", nargs="?", type=Path,
                        help="File log EDF/RM hoặc thư mục log với --cbs")
    parser.add_argument("--cbs", action="store_true", help="Vẽ Gantt hard CBS")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    if not args.cbs and args.log is None:
        parser.error("Cần chỉ định file log EDF/RM.")
    try:
        if args.cbs:
            plot_cbs(args.log, args.out)
            return 0
        runs, text = load_runs(args.log)
        check_pairs(runs, text)
        folder = args.out or Path("docs/week5/figures")
        folder.mkdir(parents=True, exist_ok=True)
        for i, run in enumerate(runs):
            target = folder / f'pair-{i//2+1}-{run["policy"]}.svg'
            draw(run, target)
            print(f"GANTT: {target}")
    except (OSError, ValueError, KeyError) as exc:
        print(f"GANTT: FAIL ({exc})")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
