#ifndef __BNO085_IMU__
#define __BNO085_IMU__

#include <Adafruit_BNO08x.h>
#include "ImuSensor.h"

class Bno085Imu : public ImuSensor {
public:
    Bno085Imu(int sdaPin,
              int sclPin,
              int intPin,
              uint8_t primaryAddr,
              uint8_t fallbackAddr,
              uint32_t i2cClockHz,
              uint32_t reportIntervalUs);

    bool begin() override;
    bool recover() override;
    ImuStatus update(ImuData& out) override;
    bool tare() override;
    bool prepareForSleep() override;
    bool isOnline() const override;

private:
    bool enableReports();
    void recoverI2cBus();
    static void quaternionToEulerDeg(float qr,
                                     float qi,
                                     float qj,
                                     float qk,
                                     float& rollDeg,
                                     float& pitchDeg,
                                     float& yawDeg);

    int sdaPin;
    int sclPin;
    int intPin;
    uint8_t primaryAddr;
    uint8_t fallbackAddr;
    uint8_t activeAddr;
    uint32_t i2cClockHz;
    uint32_t reportIntervalUs;
    bool wireStarted;
    bool online;

    Adafruit_BNO08x bno08x;
    sh2_SensorValue_t sensorValue;
};

#endif
