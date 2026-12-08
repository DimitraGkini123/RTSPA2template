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

// Pico W devices use a GPIO on the WIFI chip for the LED,
// so when building for Pico W, CYW43_WL_GPIO_LED_PIN will be defined
#ifdef CYW43_WL_GPIO_LED_PIN
#include "pico/cyw43_arch.h"
#endif

#include "utils/traces/traces.h"
#include "utils/delay.h"


// Periods and relative deadlines
#define TASK1_PERIOD pdMS_TO_TICKS(50)
#define TASK2_PERIOD pdMS_TO_TICKS(100)
#define TASK3_PERIOD pdMS_TO_TICKS(200)
#define TASK4_PERIOD pdMS_TO_TICKS(400)

#define TASK1_DEADLINE pdMS_TO_TICKS(45)
#define TASK2_DEADLINE pdMS_TO_TICKS(35)
#define TASK3_DEADLINE pdMS_TO_TICKS(85)
#define TASK4_DEADLINE pdMS_TO_TICKS(180)

// CPU budgets in milliseconds
#define TASK1_WCET 10
#define TASK2_WCET 15
#define TASK3_WCET 40
#define TASK4_WCET 20

// priorities
#define TASK1_PRIORITY 5
#define TASK2_PRIORITY 4
#define TASK3_PRIORITY 3
#define TASK4_PRIORITY 2


void Task1( void *pvParameters){
    TickType_t xLastWakeTime;
    BaseType_t xWasDelayed;
    const TickType_t xFrequency = TASK1_PERIOD;
    xLastWakeTime = 0;
    
    for (;;) {
        TickType_t deadline = xLastWakeTime + TASK1_DEADLINE;

        logEvent(1, JOB_START, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        busyDelay(TASK1_WCET);
        logEvent(1, JOB_COMPLETION, (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        xWasDelayed = xTaskDelayUntil( &xLastWakeTime, xFrequency );
        
    }
}

void Task2( void *pvParameters){
    TickType_t xLastWakeTime;
    BaseType_t xWasDelayed;
    const TickType_t xFrequency = TASK2_PERIOD;
    xLastWakeTime = 0;
    
    for (;;) {
        TickType_t deadline = xLastWakeTime + TASK2_DEADLINE;

        logEvent(2, JOB_START,(uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        busyDelay(TASK2_WCET);
        logEvent(2, JOB_COMPLETION,(uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        xWasDelayed = xTaskDelayUntil( &xLastWakeTime, xFrequency );
        
    }
}

void Task3( void *pvParameters){
    TickType_t xLastWakeTime;
    BaseType_t xWasDelayed;
    const TickType_t xFrequency = TASK3_PERIOD;
    xLastWakeTime = 0;
    
    for (;;) {
        TickType_t deadline = xLastWakeTime + TASK3_DEADLINE;

        logEvent(3, JOB_START,(uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        busyDelay(TASK3_WCET);
        logEvent(3, JOB_COMPLETION,(uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        xWasDelayed = xTaskDelayUntil( &xLastWakeTime, xFrequency );
        
    }
}

void Task4( void *pvParameters){
    TickType_t xLastWakeTime;
    BaseType_t xWasDelayed;
    const TickType_t xFrequency = TASK4_PERIOD;
    xLastWakeTime = 0;
    
    for (;;) {
        TickType_t deadline = xLastWakeTime + TASK4_DEADLINE;

        logEvent(4, JOB_START,(uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        busyDelay(TASK4_WCET);
        logEvent(4, JOB_COMPLETION,(uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        xWasDelayed = xTaskDelayUntil( &xLastWakeTime, xFrequency );
      
    }
}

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
    TaskHandle_t task1Handle;
    TaskHandle_t task2Handle;
    TaskHandle_t task3Handle;
    TaskHandle_t task4Handle;

    xTaskCreate(Task1, "Task1", 8192, NULL, TASK1_PRIORITY, &task1Handle);
    xTaskCreate(Task2, "Task2", 8192, NULL, TASK2_PRIORITY, &task2Handle);
    xTaskCreate(Task3, "Task3", 8192, NULL, TASK3_PRIORITY, &task3Handle);
    xTaskCreate(Task4, "Task4", 8192, NULL, TASK4_PRIORITY, &task4Handle);

    // Assign tasks to Core 0
    vTaskCoreAffinitySet(task1Handle, (1U << 0));
    vTaskCoreAffinitySet(task3Handle, (1U << 0));

    // Assign tasks to Core 1
    vTaskCoreAffinitySet(task2Handle, (1U << 1));
    vTaskCoreAffinitySet(task4Handle, (1U << 1));

    initLogger();
    vTaskStartScheduler();
    return 0;
}


