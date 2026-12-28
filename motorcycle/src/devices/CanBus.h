#ifndef __CAN_BUS__
#define __CAN_BUS__

#include "model/TelemetryTypes.h"

enum class CanStatus {
    OK,
    NEEDS_RECOVERY
};

class CanBus {
public:
    virtual ~CanBus() = default;
    virtual bool begin() = 0;
    virtual bool recover() = 0;
    virtual CanStatus update(CanData& out) = 0;
    virtual bool isOnline() const = 0;
};

#endif
