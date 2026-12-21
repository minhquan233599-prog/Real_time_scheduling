#!/usr/bin/env python3
"""Vẽ các tick CPU quan sát được; không nội suy thành thời gian CPU chính xác."""
import argparse
import html
from pathlib import Path
from check_rt_order import COMPLETE, NORMAL, RELEASE, TICK, check_pairs, load_runs, witness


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
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="365" viewBox="0 0 {width} 365">',
           '<rect width="100%" height="100%" fill="white"/>',
           '<g font-family="sans-serif" font-size="13" fill="#172033">',
           f'<text x="25" y="28" font-size="20">xv6 · Lịch chạy {policy} · {taskset}</text>',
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
            out.append(f'<rect x="{xpos:.2f}" y="{ypos}" width="{scale:.2f}" height="28" fill="{colors[name]}"><title>{label}</title></rect>')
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
            '<text x="25" y="355">Ô [t−1, t) biểu diễn mẫu tại tick t. Khoảng trắng có thể chứa hoạt động CPU chưa được biểu diễn.</text>',
            '</g></svg>']
    path.write_text("\n".join(out), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log")
    parser.add_argument("--out", default="docs/week5/figures")
    args = parser.parse_args()
    try:
        runs, text = load_runs(args.log)
        check_pairs(runs, text)
        folder = Path(args.out)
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
