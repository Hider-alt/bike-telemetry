#ifndef __LOGGER__
#define __LOGGER__

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

class LoggerService {
public:
    LoggerService();
    void init(unsigned long baudRate);
    void log(const String& msg);
    void log(const char* msg);
    void flush();

private:
    SemaphoreHandle_t mutex;
};

extern LoggerService Logger;

#endif
