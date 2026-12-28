#ifndef __GNSS_UART__
#define __GNSS_UART__

#include <HardwareSerial.h>
#include <TinyGPSPlus.h>
#include "GnssSensor.h"

class GnssUart : public GnssSensor {
public:
    GnssUart(uint8_t uartNum, int rxPin, int txPin, uint32_t baudRate, size_t rxBufferSize);
    bool begin() override;
    void update(GnssData& out) override;
    bool isOnline() const override;

private:
    int rxPin;
    int txPin;
    uint32_t baudRate;
    size_t rxBufferSize;
    bool online;
    HardwareSerial serial;
    TinyGPSPlus gps;
};

#endif
