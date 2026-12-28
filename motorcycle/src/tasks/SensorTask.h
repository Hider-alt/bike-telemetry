#ifndef __SENSOR_TASK__
#define __SENSOR_TASK__

#include "devices/CanBus.h"
#include "devices/GnssSensor.h"
#include "devices/ImuSensor.h"
#include "kernel/Task.h"
#include "model/Context.h"
#include "model/HWPlatform.h"

class SensorTask : public Task {
public:
    SensorTask(HWPlatform* pHWPlatform, Context* pContext);
    void tick() override;

    enum State {
        IDLE,
        SAMPLING,
        SENSOR_RECOVERY,
        TARING
    };

protected:
    void run() override;

private:
    void setState(State s);
    void handleIdle();
    void handleSampling();
    void handleSensorRecovery();
    void handleTaring();
    void updateMotionFlag();
    void reinitDegradedSensors(unsigned long nowMs);
    void pushTelemetrySnapshot();
    static float angleDeltaAbsDeg(float a, float b);

    State state;
    State stateBeforeTare;
    ImuSensor* pImu;
    GnssSensor* pGnss;
    CanBus* pCan;
    Context* pContext;

    ImuData imuState;
    GnssData gnssState;
    CanData canState;

    float prevRollDeg;
    float prevPitchDeg;
    float prevYawDeg;
    bool hasPrevAngles;
    unsigned long lastMotionMs;

    bool imuNeedsRecovery;
    bool canNeedsRecovery;
    bool imuDegraded;
    bool canDegraded;
    uint8_t imuRecoveryAttempts;
    uint8_t canRecoveryAttempts;
    unsigned long lastRecoveryAttemptMs;
    unsigned long lastDegradedRetryMs;
    unsigned long lastTelemetryPushMs;
    bool gpsNewSinceLastPush;
};

#endif
