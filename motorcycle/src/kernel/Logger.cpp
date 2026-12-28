#include "Logger.h"

LoggerService Logger;

LoggerService::LoggerService()
    : mutex(nullptr) {}

void LoggerService::init(unsigned long baudRate) {
    if (mutex == nullptr) {
        mutex = xSemaphoreCreateMutex();
    }
    Serial.begin(baudRate);
}

void LoggerService::log(const String& msg) {
    log(msg.c_str());
}

void LoggerService::log(const char* msg) {
    if (msg == nullptr) {
        return;
    }
    if (mutex != nullptr && xSemaphoreTake(mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        Serial.println(msg);
        xSemaphoreGive(mutex);
    } else if (mutex == nullptr) {
        Serial.println(msg);
    }
}

void LoggerService::flush() {
    if (mutex != nullptr && xSemaphoreTake(mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        Serial.flush();
        xSemaphoreGive(mutex);
    } else {
        Serial.flush();
    }
}
