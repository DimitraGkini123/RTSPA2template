"""Convert Pico job events to Perfetto and report observed RM response times.

CSV columns: task,event,time_ms[,core[,release_ms,absolute_deadline_ms]].
Legacy captures must begin at tick zero and contain every release for each task.
"""
import argparse
import csv
import json
import sys
from collections import defaultdict
from pathlib import Path
from typing import NamedTuple

# Used only for old logs without scheduled release and deadline fields.
# Values are (period, relative deadline) in ms for the Q4/Q5 workload.
LEGACY_TIMING = {1: (50, 45), 2: (100, 35), 3: (200, 85), 4: (400, 180)}


class Event(NamedTuple):
    task: int
    begin: int
    time: int
    core: int | None = None
    release: int | None = None
    deadline: int | None = None


def read_events(path, first_dump):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for line_no, row in enumerate(csv.reader(stream), 1):
            if not row or not row[0].strip():
                continue
            tag = row[0].strip()
            if tag.startswith("# dropped="):
                raise ValueError(f"{path}:{line_no}: {tag}, capture is incomplete")
            if tag == "====Log dump end====" and first_dump:
                break
            if tag.startswith(("====Log dump", "Connected to ", "Logging task created", "Task ")):
                continue
            try:
                if len(row) not in (3, 4, 6):
                    raise ValueError("expected 3, 4 or 6 columns")
                event = Event(*map(int, row))
                if event.begin not in (0, 1) or event.core not in (None, 0, 1):
                    raise ValueError("invalid phase or core")
                if event.task == 0:  # Original logger marks the start of USB output.
                    if first_dump and event.begin:
                        break
                    continue
                yield event
            except ValueError as exc:
                raise ValueError(f"{path}:{line_no}: {exc}") from exc


def metadata(pid, tid, kind, name):
    return dict(pid=pid, tid=tid, ph="M", name=kind + "_name", args={"name": name})


def convert(path, pid, label, first_dump=False, task_names=None):
    events = [metadata(pid, 0, "process", label)]
    active = {}
    counts = defaultdict(int)
    responses = defaultdict(list)
    legacy = False
    seen_cores = set()
    for event in read_events(path, first_dump):
        task = event.task
        if event.begin:
            if task in active:
                raise ValueError(f"{path}: duplicate start for task {task} at {event.time} ms")
            active[task] = event
            continue

        start = active.pop(task, None)
        if start is None or start.time > event.time:
            raise ValueError(f"{path}: unmatched completion for task {task} at {event.time} ms")
        if (start.core is None) != (event.core is None):
            raise ValueError(f"{path}: missing core on one boundary of task {task}")
        if (start.release, start.deadline) != (event.release, event.deadline):
            raise ValueError(f"{path}: inconsistent timing fields for task {task}")

        release, deadline = start.release, start.deadline
        if release is None and task in LEGACY_TIMING:
            legacy = True
            period, relative = LEGACY_TIMING[task]
            release = counts[task] * period
            deadline = release + relative
            if start.time >= release + period:
                raise ValueError(f"{path}: ambiguous legacy release for task {task} at {start.time} ms")
        if release is not None and (release > start.time or deadline < release):
            raise ValueError(f"{path}: invalid release or deadline for task {task}")

        # Each task gets a lane. A job can finish on a different core after migration.
        tid = pid * 1000 + task
        if not counts[task]:
            name = (task_names or {}).get(task) or f"Task {task}"
            events.append(metadata(pid, tid, "thread", name))
        counts[task] += 1
        args = {"job": counts[task], "start_ms": start.time, "finish_ms": event.time}
        if start.core is not None:
            args.update(start_core=start.core, finish_core=event.core)
            for point, action in ((start, "start"), (event, "finish")):
                core_tid = pid * 1000 + 900 + point.core
                if point.core not in seen_cores:
                    seen_cores.add(point.core)
                    events.append(metadata(pid, core_tid, "thread", f"Core {point.core} events"))
                events.append(dict(pid=pid, tid=core_tid, ph="I", s="t", cat="boundary",
                                   name=f"T{task} {action}", ts=1000 * point.time,
                                   args={"job": counts[task], "core": point.core}))
        name = f"T{task} job {counts[task]}"
        if release is not None:
            response = event.time - release
            responses[task].append((response, event.time > deadline))
            args.update(release_ms=release, deadline_ms=deadline, response_ms=response,
                        wait_ms=start.time - release, slack_ms=deadline - event.time,
                        release_source="inferred" if start.release is None else "logged")
            name += f" · R={response} ms"
            if event.time > deadline:
                name += " · LATE"
            if start.time > release:
                events.append(dict(pid=pid, tid=tid, ph="X", cat="wait", name="Waiting to start",
                                   ts=1000 * release, dur=1000 * (start.time - release), args=args))
        # This interval includes any preemption. Job boundaries cannot locate context switches.
        events.append(dict(pid=pid, tid=tid, ph="X", cat="job", name=name,
                           ts=1000 * start.time, dur=1000 * (event.time - start.time), args=args))

    if active:
        print(f"{path}: omitted unfinished jobs for tasks {sorted(active)}", file=sys.stderr)
    if not counts:
        raise ValueError(f"{path}: no complete jobs")
    if legacy:
        print(f"{path}: inferring Q5 releases from tick zero and the configured periods", file=sys.stderr)
    print(f"{label} — observed response times in ms")
    print("Task   Jobs   Best   Worst   Deadline misses")
    for task, samples in sorted(responses.items()):
        times, misses = zip(*samples)
        print(f"{task:4} {len(times):6} {min(times):6} {max(times):7} {sum(misses):17}")
    return events


def process(input_path: Path, output_path: Path, task_names=None, *, baseline=None, first_dump=False):
    if output_path.resolve() in {p.resolve() for p in (input_path, baseline) if p}:
        raise ValueError("choose a separate JSON output path")
    events = []
    if baseline:
        events.extend(convert(baseline, 1, "Single-core RM", first_dump, task_names))
    label = "Dual-core RM" if baseline else input_path.stem
    events.extend(convert(input_path, 2, label, first_dump, task_names))
    events.sort(key=lambda e: e.get("ts", -1))
    output_path.write_text(json.dumps(events, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path, nargs="?", default=Path("output.json"))
    parser.add_argument("--baseline", type=Path, help="single-core RM CSV for comparison")
    parser.add_argument("--first-dump", action="store_true", help="use only the first buffered batch")
    args = parser.parse_args()
    try:
        process(args.input, args.output, baseline=args.baseline, first_dump=args.first_dump)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
