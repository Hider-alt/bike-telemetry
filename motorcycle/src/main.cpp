#include <Arduino.h>
#include "config.h"
#include "kernel/Logger.h"
#include "model/Context.h"
#include "model/HWPlatform.h"
#include "tasks/CanDiscoveryTask.h"
#include "tasks/LoggerTask.h"
#include "tasks/SensorTask.h"
#include "tasks/SupervisorTask.h"
#include "tasks/TestHWTask.h"
#include "tasks/WirelessTask.h"

// #define __TESTING_HW__

static HWPlatform* pHWPlatform = nullptr;
#if !defined(__TESTING_HW__) && !defined(__CAN_DISCOVERY__)
static Context* pContext = nullptr;
#endif

void setup() {
    Logger.init(SERIAL_BAUD_RATE);
    delay(500);
    Logger.log(F(":::::: Motorcycle Telemetry System ::::::"));

    pHWPlatform = new HWPlatform();
    pHWPlatform->init();

#if !defined(__TESTING_HW__) && !defined(__CAN_DISCOVERY__)
    pContext = new Context(TELEMETRY_QUEUE_LENGTH);
    if (!pContext->isValid()) {
        Logger.log(F("[MAIN] FATAL: Failed to allocate FreeRTOS IPC primitives"));
        return;
    }

    SupervisorTask* pSupervisorTask = new SupervisorTask(pHWPlatform, pContext);
    pSupervisorTask->init(TASK_PERIOD_SUPERVISOR_MS);

    SensorTask* pSensorTask = new SensorTask(pHWPlatform, pContext);
    pSensorTask->init(TASK_PERIOD_SENSOR_MS);

    LoggerTask* pLoggerTask = new LoggerTask(pHWPlatform, pContext);
    WirelessTask* pWirelessTask = new WirelessTask(pHWPlatform, pContext);

    // Core 1 runs deterministic 50 Hz sensor acquisition; Core 0 runs Supervisor, SD logger, and Wi-Fi
    const bool ok =
        pSensorTask->start("taskSensors", TASK_STACK_SENSORS, TASK_PRIO_SENSORS, CORE_SENSORS) &&
        pLoggerTask->start("taskLogger", TASK_STACK_LOGGER, TASK_PRIO_LOGGER, CORE_SYSTEM) &&
        pWirelessTask->start("taskWireless", TASK_STACK_WIRELESS, TASK_PRIO_WIRELESS, CORE_SYSTEM) &&
        pSupervisorTask->start("taskSupervisor", TASK_STACK_SUPERVISOR, TASK_PRIO_SUPERVISOR, CORE_SYSTEM);

    if (!ok) {
        Logger.log(F("[MAIN] FATAL: Failed to start one or more FreeRTOS tasks"));
        return;
    }

    Logger.log(F("[MAIN] FreeRTOS tasks started"));
#elif defined(__CAN_DISCOVERY__)
    CanDiscoveryTask* pDiscoveryTask = new CanDiscoveryTask(pHWPlatform);
    if (!pDiscoveryTask->start("taskCanDisc", TASK_STACK_CAN_DISCOVERY, 2, CORE_SYSTEM)) {
        Logger.log(F("[MAIN] FATAL: Failed to start CanDiscoveryTask"));
        return;
    }

    Logger.log(F("[MAIN] CAN Discovery Mode Initialized"));
#else
    TestHWTask* pTestHWTask = new TestHWTask(pHWPlatform);
    pTestHWTask->init(TASK_PERIOD_TEST_HW_MS);
    pTestHWTask->start("TestHWTask", TASK_STACK_SUPERVISOR, 1, CORE_SENSORS);

    Logger.log(F("[MAIN] Hardware Test Mode Initialized"));
#endif
}

void loop() {
    vTaskDelete(nullptr);
}
