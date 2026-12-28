#ifndef __CONTEXT__
#define __CONTEXT__

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/queue.h>
#include "model/TelemetryTypes.h"

/**
 * Inter-task IPC container holding the fixed-size telemetry queue and
 * the system command/event group. No raw shared mutable globals exist.
 */
class Context {
public:
    explicit Context(size_t queueLength);
    ~Context();

    bool isValid() const;

    /* Data Channel (telemetryQueue) */
    bool sendTelemetry(const TelemetryPacket& packet);
    bool receiveTelemetry(TelemetryPacket& packet, TickType_t waitTicks);
    UBaseType_t getQueuedCount() const;
    void resetTelemetryQueue();

    /* Control Channel (sysEvents) */
    void setBits(EventBits_t bits);
    void clearBits(EventBits_t bits);
    void setLevelBit(EventBits_t bit, bool enabled);
    EventBits_t getBits() const;
    EventBits_t waitBits(EventBits_t bitsToWaitFor,
                         bool clearOnExit,
                         bool waitForAll,
                         TickType_t waitTicks);

    /* Convenience check-and-clear for single command/event bits */
    bool consumeBit(EventBits_t bit);

    QueueHandle_t getTelemetryQueue() const;
    EventGroupHandle_t getSysEvents() const;

private:
    QueueHandle_t telemetryQueue;
    EventGroupHandle_t sysEvents;
};

#endif
