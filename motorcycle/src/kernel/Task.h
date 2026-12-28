#ifndef __TASK__
#define __TASK__

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

/**
 * Base FreeRTOS task pinned to a core.
 * Periodic tasks call init(periodMs) and override tick().
 * Event-driven tasks override run() to block on FreeRTOS primitives.
 */
class Task {
public:
    Task()
        : periodMs(50),
          taskHandle(nullptr),
          stateTimestamp(0),
          justEntered(false) {}

    virtual ~Task() = default;

    virtual void init(int period) {
        periodMs = period > 0 ? period : 50;
    }

    bool start(const char* name, uint32_t stackSize, UBaseType_t priority, BaseType_t coreId) {
        BaseType_t res = xTaskCreatePinnedToCore(
            taskRunner,
            name,
            stackSize,
            this,
            priority,
            &taskHandle,
            coreId
        );
        return res == pdPASS;
    }

    TaskHandle_t getHandle() const {
        return taskHandle;
    }

    virtual void tick() {}

protected:
    virtual void run() {
        TickType_t lastWakeTime = xTaskGetTickCount();
        const TickType_t periodTicks = pdMS_TO_TICKS(periodMs);

        for (;;) {
            tick();
            vTaskDelayUntil(&lastWakeTime, periodTicks > 0 ? periodTicks : 1);
        }
    }

    void onStateChanged() {
        stateTimestamp = millis();
        justEntered = true;
    }

    unsigned long elapsedTimeInState() const {
        return millis() - stateTimestamp;
    }

    bool checkAndSetJustEntered() {
        const bool wasJustEntered = justEntered;
        if (justEntered) {
            justEntered = false;
        }
        return wasJustEntered;
    }

private:
    static void taskRunner(void* pvParameters) {
        Task* self = static_cast<Task*>(pvParameters);
        self->run();
        vTaskDelete(nullptr);
    }

    int periodMs;
    TaskHandle_t taskHandle;
    unsigned long stateTimestamp;
    bool justEntered;
};

#endif
