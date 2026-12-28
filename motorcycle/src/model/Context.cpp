#include "Context.h"

Context::Context(size_t queueLength)
    : telemetryQueue(xQueueCreate(queueLength, sizeof(TelemetryPacket))),
      sysEvents(xEventGroupCreate()) {}

Context::~Context() {
    if (telemetryQueue != nullptr) {
        vQueueDelete(telemetryQueue);
        telemetryQueue = nullptr;
    }
    if (sysEvents != nullptr) {
        vEventGroupDelete(sysEvents);
        sysEvents = nullptr;
    }
}

bool Context::isValid() const {
    return (telemetryQueue != nullptr) && (sysEvents != nullptr);
}

bool Context::sendTelemetry(const TelemetryPacket& packet) {
    if (telemetryQueue == nullptr) {
        return false;
    }
    return xQueueSend(telemetryQueue, &packet, 0) == pdPASS;
}

bool Context::receiveTelemetry(TelemetryPacket& packet, TickType_t waitTicks) {
    if (telemetryQueue == nullptr) {
        return false;
    }
    return xQueueReceive(telemetryQueue, &packet, waitTicks) == pdPASS;
}

UBaseType_t Context::getQueuedCount() const {
    if (telemetryQueue == nullptr) {
        return 0;
    }
    return uxQueueMessagesWaiting(telemetryQueue);
}

void Context::resetTelemetryQueue() {
    if (telemetryQueue != nullptr) {
        xQueueReset(telemetryQueue);
    }
}

void Context::setBits(EventBits_t bits) {
    if (sysEvents != nullptr && bits != 0) {
        xEventGroupSetBits(sysEvents, bits);
    }
}

void Context::clearBits(EventBits_t bits) {
    if (sysEvents != nullptr && bits != 0) {
        xEventGroupClearBits(sysEvents, bits);
    }
}

void Context::setLevelBit(EventBits_t bit, bool enabled) {
    if (enabled) {
        setBits(bit);
    } else {
        clearBits(bit);
    }
}

EventBits_t Context::getBits() const {
    if (sysEvents == nullptr) {
        return 0;
    }
    return xEventGroupGetBits(sysEvents);
}

EventBits_t Context::waitBits(EventBits_t bitsToWaitFor,
                              bool clearOnExit,
                              bool waitForAll,
                              TickType_t waitTicks) {
    if (sysEvents == nullptr) {
        return 0;
    }
    return xEventGroupWaitBits(
        sysEvents,
        bitsToWaitFor,
        clearOnExit ? pdTRUE : pdFALSE,
        waitForAll ? pdTRUE : pdFALSE,
        waitTicks
    );
}

bool Context::consumeBit(EventBits_t bit) {
    if (sysEvents == nullptr || bit == 0) {
        return false;
    }
    const EventBits_t prev = xEventGroupClearBits(sysEvents, bit);
    return (prev & bit) != 0;
}

QueueHandle_t Context::getTelemetryQueue() const {
    return telemetryQueue;
}

EventGroupHandle_t Context::getSysEvents() const {
    return sysEvents;
}
