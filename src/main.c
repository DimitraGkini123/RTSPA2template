/**
 * Copyright (c) 2020 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "pico/stdlib.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
#include "utils/mlTask.h"

// Pico W devices use a GPIO on the WIFI chip for the LED,
// so when building for Pico W, CYW43_WL_GPIO_LED_PIN will be defined
#ifdef CYW43_WL_GPIO_LED_PIN
#include "pico/cyw43_arch.h"
#endif

#include "utils/traces/traces.h"
#include "utils/highPrioTask.h"
#include "utils/delay.h"


//define the deadlines 
#define TIMEKEEPING_DEADLINE pdMS_TO_TICKS(100)
#define DISPLAY_DEADLINE     pdMS_TO_TICKS(100)
#define INPUT_DEADLINE       pdMS_TO_TICKS(50)

typedef enum state {
    CLEARED,
    RUNNING,
    PAUSED
} state;

state sw_state = CLEARED;

uint32_t count = 0;

typedef struct {
    uint32_t met;  //met deadlines
    uint32_t missed; //missed deadlines
} Deadlines;

static Deadlines timekeepingtask = {0,0};
static Deadlines displaytask = {0,0};
static Deadlines inputtask = {0,0};

void countDeadlines ( Deadlines *statistics, TickType_t deadline ){
    TickType_t now = xTaskGetTickCount();

     if ((int32_t)(now - deadline) > 0) {
        statistics->missed++;
    } else {
        statistics->met++;
    }
}

//we should print the deadlines only when it is cleared or paused
void printDeadlines(void) {
    printf("\n--- Deadline Statistics ---\n");

    printf("Timekeeping: Met = %lu, Missed = %lu\n",
           (unsigned long)timekeepingtask.met,
           (unsigned long)timekeepingtask.missed);

    printf("Display: Met = %lu, Missed = %lu\n",
           (unsigned long)displaytask.met,
           (unsigned long)displaytask.missed);

    printf("Input: Met = %lu, Missed = %lu\n",
           (unsigned long)inputtask.met,
           (unsigned long)inputtask.missed);
}


void vTimeKeeping(void *pvParameters) {
    TickType_t xLastWakeTime = xTaskGetTickCount();
    BaseType_t xWasDelayed;
    const TickType_t xFrequency = pdMS_TO_TICKS(100); 
    for (;;) {
        TickType_t deadline = xLastWakeTime + TIMEKEEPING_DEADLINE;

        logEvent(1, JOB_START, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        //printf("Task Input is running\n");
        if (sw_state == RUNNING) {
            count++;
        }
        else if (sw_state == CLEARED) {
            count = 0;
        }
        busyDelay(pdMS_TO_TICKS(1));
        logEvent(1, JOB_COMPLETION, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
     
        countDeadlines(&timekeepingtask, deadline);
        
        xWasDelayed = xTaskDelayUntil( &xLastWakeTime, xFrequency );
    }
}



void vInput(void *pvParameters) {

    TickType_t xLastWakeTime;
    BaseType_t xWasDelayed;
    const TickType_t xFrequency = pdMS_TO_TICKS(50);
    xLastWakeTime = xTaskGetTickCount();

    for (;;) {
        TickType_t deadline = xLastWakeTime + INPUT_DEADLINE;
        //printf("Task Input is running\n");
        logEvent(2, JOB_START, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        int input_char;
        //input_char = getchar();
        input_char = getchar_timeout_us(0); //made it non-blobking
        bool printStats = false;
        if (input_char == ' '){
            if (sw_state == CLEARED) {
                sw_state = RUNNING;
            }
            else if (sw_state == RUNNING) {
                sw_state = PAUSED;
                printf("Paused at tick %lu, count %lu tenths\n",
                       (unsigned long)xTaskGetTickCount(),
                       (unsigned long)count);
                printStats = true;
            }
            else if (  sw_state == PAUSED) {
                sw_state = RUNNING;
            }
        }
        else if ( input_char == 'r'){
            if ( sw_state == PAUSED ){
                sw_state = CLEARED;
                printStats = true;
            }
        }
        busyDelay(pdMS_TO_TICKS(1));
        logEvent(2, JOB_COMPLETION, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));

        countDeadlines(&inputtask, deadline);
        xWasDelayed = xTaskDelayUntil( &xLastWakeTime, xFrequency );

        if (printStats) {
            printDeadlines();
        }
    }

}

void vDisplay(void *pvParameters) {
    TickType_t xLastWakeTime;
    BaseType_t xWasDelayed;
    const TickType_t xFrequency = pdMS_TO_TICKS(100);
    xLastWakeTime = xTaskGetTickCount();
    
    for (;;) {
        TickType_t deadline = xLastWakeTime + DISPLAY_DEADLINE;

        logEvent(3, JOB_START, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        printf("%d.%d\n", count / 10, count % 10);
        busyDelay(pdMS_TO_TICKS(1));
        logEvent(3, JOB_COMPLETION, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        countDeadlines(&displaytask, deadline);
        xWasDelayed = xTaskDelayUntil( &xLastWakeTime, xFrequency );
        
    }
}


/* void vCounter(void *pvParameters) {
    TickType_t xLastWakeTime;
    BaseType_t xWasDelayed;
    const uint32_t taskID = 99;
    const TickType_t xFrequency = pdMS_TO_TICKS(100);
    uint32_t counter = 0;
    xLastWakeTime = 0;
    xWasDelayed = xTaskDelayUntil( &xLastWakeTime, pdMS_TO_TICKS(3500));  // 3.5 second wait from 0 (scheduler start) 
    while (true) {
        logEvent(taskID, JOB_START, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        printf("%" PRIu32 "\n", counter);
        counter++;
        busyDelay(pdMS_TO_TICKS(1));
        logEvent(taskID, JOB_COMPLETION, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        //vTaskDelay(xFrequency);
        xWasDelayed = xTaskDelayUntil( &xLastWakeTime, xFrequency );
    }
} */

// function that makes the LED blink
/* void vLedBlink(void *pvParameters) {
    TickType_t xLastWakeTime;
    BaseType_t xWasDelayed;
    const uint32_t taskID = 1;
    const TickType_t xFrequency = pdMS_TO_TICKS(2000);
    xLastWakeTime = xTaskGetTickCount ();
    for (;;) {
        // record the time at which the task started the execution of a job
        logEvent(taskID, JOB_START, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        // switch the LED on
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1);
        // busy wait for 200 ms
        busyDelay(pdMS_TO_TICKS(200));
        // switch the LED off
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 0);
        // busy wait for 200 ms
        busyDelay(pdMS_TO_TICKS(200));
        // record the time at which the task completed the execution of a job
        logEvent(taskID, JOB_COMPLETION, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        xWasDelayed = xTaskDelayUntil( &xLastWakeTime, xFrequency );
        // vTaskDelay(xFrequency);
    }
    // should never reach here
    vTaskDelete(NULL);
} */

int main() {
    stdio_init_all();
    // wait for the usb connection to be completed
    while (!stdio_usb_connected()) {
        sleep_ms(100);
    }
    printf("Connected to Raspberry Pi Pico\n");

    if (cyw43_arch_init()) {
        printf("Wi-Fi init failed");
        return -1;
    }   

    xTaskCreate(vInput, "vInput", 8192, NULL, 5, NULL);
    xTaskCreate(vTimeKeeping, "vTimeKeeping", 8192, NULL, 4, NULL);
    xTaskCreate(vDisplay, "vDisplay", 8192, NULL, 2, NULL);
    initLogger();
    addMLTask();
    // start the scheduler
    vTaskStartScheduler();
    printf("Scheduler started\n");
    /* for( ;; )
    {
        // should never reach here
    } */
    return 0;
}


