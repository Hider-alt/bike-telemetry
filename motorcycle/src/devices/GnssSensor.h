#ifndef __GNSS_SENSOR__
#define __GNSS_SENSOR__

#include "model/TelemetryTypes.h"

class GnssSensor {
public:
    virtual ~GnssSensor() = default;
    virtual bool begin() = 0;
    virtual void update(GnssData& out) = 0;
    virtual bool isOnline() const = 0;
};

#endif
