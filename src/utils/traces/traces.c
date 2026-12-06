#include "utils/traces/traces.h"
#include "pico/platform.h"
#include <stdio.h>

typedef struct {
    uint32_t timeMs;
    uint32_t releaseMs;
    uint32_t deadlineMs;
    uint32_t task;
    uint8_t event;
    uint8_t core;
    bool periodic;
} LogEntry;

static LogEntry buffers[2][MAX_LOG_SIZE];
static unsigned activeBuffer;
static unsigned count;
static unsigned dropped;
static SemaphoreHandle_t logSemaphore;

static void appendEvent(LogEntry entry)
{
    if (!logSemaphore) {
        return;
    }

    // Sample the core and timestamp together, and publish the whole row atomically.
    taskENTER_CRITICAL();
    if (entry.periodic) {
        entry.timeMs = xTaskGetTickCount() * portTICK_PERIOD_MS;
    }
    entry.core = get_core_num();
    if (count < MAX_LOG_SIZE) {
        buffers[activeBuffer][count++] = entry;
    } else {
        dropped++;
    }
    bool notify = count == LOG_WATERMARK;
    taskEXIT_CRITICAL();

    if (notify) {
        xSemaphoreGive(logSemaphore);
    }
}

void logJobEvent(uint32_t taskNum, EventType event, TickType_t release, TickType_t deadline)
{
    appendEvent((LogEntry) {
        .task = taskNum, .event = event, .periodic = true,
        .releaseMs = release * portTICK_PERIOD_MS,
        .deadlineMs = deadline * portTICK_PERIOD_MS,
    });
}

void logEvent(uint32_t taskNum, EventType event, uint32_t timestamp)
{
    appendEvent((LogEntry) {.task = taskNum, .event = event, .timeMs = timestamp});
}

static void vLoggingTask(void *parameters)
{
    for (;;) {
        xSemaphoreTake(logSemaphore, pdMS_TO_TICKS(LOGGING_PERIOD_MS));

        // Switch buffers before USB output so new events enter the next batch.
        taskENTER_CRITICAL();
        const LogEntry *batch = buffers[activeBuffer];
        unsigned size = count;
        unsigned lost = dropped;
        activeBuffer ^= 1;
        count = 0;
        dropped = 0;
        taskEXIT_CRITICAL();

        if (size == 0) {
            continue;
        }
        printf("====Log dump start====\n");
        if (lost) {
            printf("# dropped=%u\n", lost);
        }
        for (unsigned i = 0; i < size; i++) {
            const LogEntry *e = &batch[i];
            if (e->periodic) {
                printf("%u,%u,%u,%u,%u,%u\n", (unsigned)e->task, e->event,
                       (unsigned)e->timeMs, e->core, (unsigned)e->releaseMs,
                       (unsigned)e->deadlineMs);
            } else {
                printf("%u,%u,%u,%u\n", (unsigned)e->task, e->event,
                       (unsigned)e->timeMs, e->core);
            }
        }
        printf("====Log dump end====\n");
    }
}

void initLogger(void)
{
    logSemaphore = xSemaphoreCreateBinary();
    if (!logSemaphore || xTaskCreate(vLoggingTask, "Logging Task", 8192, NULL, 1, NULL) != pdPASS) {
        printf("Failed to initialize logger\n");
        return;
    }
    printf("Logging task created\n");
}
