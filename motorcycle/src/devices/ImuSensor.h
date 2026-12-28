#ifndef __IMU_SENSOR__
#define __IMU_SENSOR__

#include "model/TelemetryTypes.h"

enum class ImuStatus {
    OK,
    NEEDS_RECOVERY
};

class ImuSensor {
public:
    virtual ~ImuSensor() = default;
    virtual bool begin() = 0;
    virtual bool recover() = 0;
    virtual ImuStatus update(ImuData& out) = 0;
    virtual bool tare() = 0;
    virtual bool prepareForSleep() = 0;
    virtual bool isOnline() const = 0;
};

#endif
