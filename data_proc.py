# Function to convert CSV data to the required JSON format with preemptions handled
# The example for mat that is needed:
# {
#  "name": "task4",
#  "cat": "task",
#  "ph": "B",
#  "pid": 4,
#  "tid": "task4",
#  "ts": 0
# }

import argparse
import csv
from collections import defaultdict
from collections.abc import Iterable, Iterator
from pathlib import Path
from typing import Literal, NamedTuple

type Phase = Literal["B", "E"]


class Log(NamedTuple):
  """The format of a log"""

  task_nr: int  # Task number
  phase: Phase  # Begin or end of task
  timestamp: int
  core: int | None  # On which core the task was ran


def extract_log(raw: list[str]) -> Log:
  """Extract log from CSV reader output"""
  length = len(raw)
  with_core = length == 4

  if length not in (3, 4):
    raise ValueError(f"CSV row has {length} fields, expected 3 or 4")

  raw_phase = int(raw[1])

  if raw_phase not in (0, 1):
    raise ValueError(f"CSV row raw phase is {raw_phase}, expected 0 or 1")

  task_nr = int(raw[0])
  phase = "B" if raw_phase == 1 else "E"
  timestamp = int(raw[2])
  core = int(raw[3]) if with_core else None

  return Log(task_nr, phase, timestamp, core)


def extract_raw(log: Log) -> list[str]:
  """Extract CVS reader output from log"""
  task_nr, phase, timestamp, core = log

  raw = [str(task_nr), str(1 if phase == "B" else 0), str(timestamp)]

  if core is not None:
    raw.append(str(core))

  return raw


def is_zero_task(begin_task: Log, end_task: Log) -> bool:
  """Filter out a task that begins and ends on the same timestamp"""
  return (
    begin_task.task_nr == end_task.task_nr
    and begin_task.phase == "B"
    and end_task.phase == "E"
    and begin_task.timestamp == end_task.timestamp
    and begin_task.core == end_task.core
  )


def preempt_logs_internal(logs: Iterable[Log]) -> Iterator[Log]:
  # Stack to track the currently active task on top of the stack, and preempted tasks in the rest
  active_tasks_per_core: defaultdict[int | None, list[int]] = defaultdict(list)

  # Add lines to the logging to model preemption
  previous_log: Log | None = None
  for log in logs:
    task_nr, phase, timestamp, core = log

    # Sanity check on timestamp
    if previous_log is not None:        
      assert previous_log.timestamp <= timestamp, (
        f"A task can not go back into time, previous timestamp {previous_log.timestamp} is not less than {timestamp}"
      )
    previous_log = log

    active_tasks_nrs = active_tasks_per_core[core]

    # If the logging mentions that a task begins ...
    if phase == "B":
      # ... we check if there's already a running task.
      if active_tasks_nrs != []:
        # If so, we need to add a line to preempt it.
        running_task_nr = active_tasks_nrs[-1]

        yield Log(running_task_nr, "E", timestamp, core)

      # In any case, we add the new task.
      active_tasks_nrs.append(task_nr)
      yield log

    # If the logging mentions that a task ends ...
    elif phase == "E":
      running_task_nr = active_tasks_nrs[-1]
      # ... we check for sanity that it is actually the currently active task ...
      if task_nr == running_task_nr:
        # ..and then add it to the list and remove it from the active tasks.
        yield log
        active_tasks_nrs.pop()
      else:
        raise RuntimeError(f"""
          ERROR: current ending task {task_nr}
          is not the last active task {running_task_nr} in core {core}
          (at timestamp ({timestamp})).
        """)

      # If there is an active task left (due to preemption) ...
      if active_tasks_nrs != []:
        # ... we should restart it.
        ready_task_nr = active_tasks_nrs[-1]
        yield Log(ready_task_nr, "B", timestamp, core)

  # Quickly end each task running
  for core in active_tasks_per_core:
    active_tasks_nrs = active_tasks_per_core[core]
    last_timestamp = (previous_log.timestamp if previous_log is not None else 0) + 1

    # End the last running task
    if active_tasks_nrs != []:
      running_task_nr = active_tasks_nrs.pop()
      yield Log(running_task_nr, "E", last_timestamp, core)
    # Discard the preempted tasks


def preempt_logs(logs: Iterable[Log]) -> Iterator[Log]:
  """Deduce preemption from the logs, and add it"""

  preempted_logs = preempt_logs_internal(logs)

  # Filter out all zero length tasks on each core
  # Sometimes zero logs are created due to the nature of the code
  previous_log: Log | None = next(preempted_logs, None)

  if previous_log is None:
    return

  for log in preempted_logs:
    if not is_zero_task(previous_log, log):
      yield previous_log
      previous_log = log
    else:
      # Discard current too
      print(f"WARNING: task {previous_log.task_nr} begins and ends at the same timestamp ({previous_log.timestamp}) on core {previous_log.core if previous_log.core is not None else 0}, discarding it")
      previous_log = next(preempted_logs)

  yield previous_log


def process(
  input_path: Path, output_path: Path, task_names: dict[int, str] | None = None
) -> None:
  """Add task 'end' when that is missing.

  The program perfetto does not properly handle traces, in which
  the preemption/ending of a task is missing. This adds it.
  """

  with open(input_path, "r") as csvfile:
    csvreader = csv.reader(csvfile)
    logs = (extract_log(line) for line in csvreader)

    # Preempt logs
    preempted_logs = preempt_logs(logs)

    # Lastly, we convert every line to a json output for the tracing tool
    with open(output_path, mode="w") as jsonfile:
      jsonfile.write("[\n")
      for task_nr, phase, timestamp, core in preempted_logs:
        json_element = f"""\t{{"name": "task {task_nr}","cat": "task","ph": "{phase}","pid": "{task_names[task_nr] or task_nr if task_names is not None and task_nr in task_names else task_nr}","tid": "core {core if core is not None else 0}","ts": {timestamp * 1000}}},\n"""

        jsonfile.write(json_element)
      jsonfile.write("]")


def main() -> None:
  parser = argparse.ArgumentParser(
    description="Convert task logs (CSV) to a Perfetto trace (JSON).",
  )
  parser.add_argument(
    "input",
    type=Path,
    metavar="INPUT",
    help="path of the CSV file to read",
  )
  parser.add_argument(
    "output",
    type=Path,
    metavar="OUTPUT",
    nargs="?",
    default=Path("output.json"),
    help="path of the JSON file to write (default: output.json)",
  )
  args = parser.parse_args()

  process(args.input, args.output, task_names=None)


if __name__ == "__main__":
  main()
