# Real-Time Systems Assignment 1

The root project is the Part 2 stopwatch with the revised priorities from
Q2.3. The project in variants/part1-periodic-tasks is the
Part 1 release-offset implementation from Q1.3.


## Part 1 — Periodic tasks

For the Q1.1 and Q1.2 configurations, edit
variants/part1-periodic-tasks/src/main.c and rebuild:

| Experiment | Delay at the end of each LED and Counter job | Counter interval | Extra high-priority task |
| --- | --- | --- | --- |
| Q1.1 | vTaskDelay(xFrequency) | 1 s or 10 ms | Off and on for each interval |
| Q1.2 | xTaskDelayUntil(&xLastWakeTime, xFrequency) | 1 s or 10 ms | Off and on for each interval |
| Q1.3 (included) | xTaskDelayUntil(&xLastWakeTime, xFrequency) | 100 ms | Off |

For Q1.1 and Q1.2, remove the one-time Counter delay of 3.5 s. In Q1.2,
initialize Counter's xLastWakeTime with xTaskGetTickCount() before its
loop, as LED Blink already does. Set Counter's xFrequency to
pdMS_TO_TICKS(1000) or pdMS_TO_TICKS(10) and leave the LED delay at 2 s.
For the high-priority cases, enable addHighPriorityTask() in the
main function.

## Part 2 — Stopwatch

| Task | Original priorities for Q2.1 | Revised priorities for Q2.3 (included) |
| --- | ---: | ---: |
| Input | 2 | 5 |
| Timekeeping | 3 | 4 |
| ML | 30 | 3 |
| Display | 1 | 2 |
| Logger | 31 | 1 |

