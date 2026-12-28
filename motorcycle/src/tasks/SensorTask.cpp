#include "SensorTask.h"
#include <cmath>
#include "config.h"
#include "kernel/Logger.h"

SensorTask::SensorTask(HWPlatform* pHWPlatform, Context* pContext)
    : state(IDLE),
      stateBeforeTare(IDLE),
      pImu(pHWPlatform->getImu()),
      pGnss(pHWPlatform->getGnss()),
      pCan(pHWPlatform->getCanBus()),
      pContext(pContext),
      imuState{},
      gnssState{},
      canState{},
      prevRollDeg(0.0f),
      prevPitchDeg(0.0f),
      prevYawDeg(0.0f),
      hasPrevAngles(false),
      lastMotionMs(0),
      imuNeedsRecovery(false),
      canNeedsRecovery(false),
      imuDegraded(false),
      canDegraded(false),
      imuRecoveryAttempts(0),
      canRecoveryAttempts(0),
      lastRecoveryAttemptMs(0),
      lastDegradedRetryMs(0),
      lastTelemetryPushMs(0),
      gpsNewSinceLastPush(false) {
    setState(IDLE);
}

void SensorTask::run() {
    const bool imuOk = pImu->begin();
    pGnss->begin();
    const bool canOk = pCan->begin();

    imuDegraded = !imuOk;
    canDegraded = !canOk;
    lastDegradedRetryMs = millis();

    pContext->setBits(SysEvents::BIT_SENSORS_READY);
    Task::run();
}

void SensorTask::tick() {
    switch (state) {
        case IDLE:
            handleIdle();
            break;

        case SAMPLING:
            handleSampling();
            break;

        case SENSOR_RECOVERY:
            handleSensorRecovery();
            break;

        case TARING:
            handleTaring();
            break;
    }
}

void SensorTask::handleIdle() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SEN] IDLE"));
    }
    
    if (pContext->consumeBit(SysEvents::CMD_PREPARE_SLEEP)) {
        pImu->prepareForSleep();
        pContext->setBits(SysEvents::EVT_IMU_SLEEP_READY);
    } else if (pContext->consumeBit(SysEvents::CMD_TARE_BNO)) {
        stateBeforeTare = IDLE;
        setState(TARING);
    } else if (pContext->consumeBit(SysEvents::CMD_START_SAMPLING)) {
        setState(SAMPLING);
    }
}

void SensorTask::handleSampling() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SEN] SAMPLING"));
        hasPrevAngles = false;
        lastTelemetryPushMs = 0;
        gpsNewSinceLastPush = false;
    }

    if (pContext->consumeBit(SysEvents::CMD_STOP_SAMPLING)) {
        pContext->clearBits(
            SysEvents::CMD_START_SAMPLING |
            SysEvents::BIT_TELEMETRY_ACTIVE |
            SysEvents::BIT_ENGINE_ON |
            SysEvents::BIT_BIKE_MOVING
        );
        setState(IDLE);
        return;
    }

    if (pContext->consumeBit(SysEvents::CMD_TARE_BNO)) {
        stateBeforeTare = SAMPLING;
        setState(TARING);
        return;
    }

    pGnss->update(gnssState);
    if (gnssState.gps_new) {
        gpsNewSinceLastPush = true;
    }
    const CanStatus canStatus = pCan->update(canState);
    const ImuStatus imuStatus = pImu->update(imuState);

    if (imuStatus == ImuStatus::NEEDS_RECOVERY || canStatus == CanStatus::NEEDS_RECOVERY) {
        imuNeedsRecovery = (imuStatus == ImuStatus::NEEDS_RECOVERY);
        canNeedsRecovery = (canStatus == CanStatus::NEEDS_RECOVERY);
        imuRecoveryAttempts = 0;
        canRecoveryAttempts = 0;
        lastRecoveryAttemptMs = 0;
        setState(SENSOR_RECOVERY);
        return;
    }

    const unsigned long now = millis();
    reinitDegradedSensors(now);

    pContext->setLevelBit(SysEvents::BIT_ENGINE_ON, canState.engine_on);
    updateMotionFlag();
    const bool telemetryActive = (pContext->getBits() & SysEvents::BIT_TELEMETRY_ACTIVE) != 0;
    if (telemetryActive) {
        if (lastTelemetryPushMs == 0 || (now - lastTelemetryPushMs) >= TELEMETRY_LOG_INTERVAL_MS) {
            lastTelemetryPushMs = now;
            pushTelemetrySnapshot();
            gpsNewSinceLastPush = false;
        }
    } else {
        lastTelemetryPushMs = 0;
        gpsNewSinceLastPush = false;
    }
}

void SensorTask::handleSensorRecovery() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SEN] SENSOR_RECOVERY"));
    }

    if (pContext->consumeBit(SysEvents::CMD_STOP_SAMPLING)) {
        pContext->clearBits(
            SysEvents::CMD_START_SAMPLING |
            SysEvents::BIT_TELEMETRY_ACTIVE |
            SysEvents::BIT_ENGINE_ON |
            SysEvents::BIT_BIKE_MOVING
        );
        setState(IDLE);
        return;
    }

    const unsigned long now = millis();
    if (lastRecoveryAttemptMs != 0 && (now - lastRecoveryAttemptMs) < SENSOR_RECOVERY_BACKOFF_MS) {
        return;
    }
    lastRecoveryAttemptMs = now;

    if (imuNeedsRecovery) {
        if (pImu->recover()) {
            imuNeedsRecovery = false;
            imuDegraded = false;
        } else if (++imuRecoveryAttempts >= SENSOR_RECOVERY_MAX_ATTEMPTS) {
            Logger.log(F("[SEN] IMU recovery exhausted - entering degraded mode"));
            imuNeedsRecovery = false;
            imuDegraded = true;
            lastDegradedRetryMs = now;
        }
    }

    if (canNeedsRecovery) {
        if (pCan->recover()) {
            canNeedsRecovery = false;
            canDegraded = false;
        } else if (++canRecoveryAttempts >= SENSOR_RECOVERY_MAX_ATTEMPTS) {
            Logger.log(F("[SEN] CAN recovery exhausted - entering degraded mode"));
            canNeedsRecovery = false;
            canDegraded = true;
            lastDegradedRetryMs = now;
        }
    }

    if (!imuNeedsRecovery && !canNeedsRecovery) {
        setState(SAMPLING);
    }
}

void SensorTask::handleTaring() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SEN] TARING"));
    }
    pContext->clearBits(SysEvents::EVT_TARE_DONE | SysEvents::EVT_TARE_ERR);
    if (pImu->tare()) {
        pContext->setBits(SysEvents::EVT_TARE_DONE);
    } else {
        pContext->setBits(SysEvents::EVT_TARE_ERR);
    }
    hasPrevAngles = false;
    setState(stateBeforeTare);
}

void SensorTask::setState(State s) {
    state = s;
    onStateChanged();
}

void SensorTask::updateMotionFlag() {
    bool movingNow = false;

    if (pImu->isOnline() && imuState.has_accel) {
        const float magSq =
            imuState.acc_x * imuState.acc_x +
            imuState.acc_y * imuState.acc_y +
            imuState.acc_z * imuState.acc_z;
        const float threshSq = MOTION_ACCEL_THRESHOLD_MS2 * MOTION_ACCEL_THRESHOLD_MS2;
        if (magSq >= threshSq) {
            movingNow = true;
        }
    }

    if (pImu->isOnline() && imuState.has_orientation) {
        if (hasPrevAngles) {
            const float dRoll = angleDeltaAbsDeg(imuState.roll_deg, prevRollDeg);
            const float dPitch = angleDeltaAbsDeg(imuState.pitch_deg, prevPitchDeg);
            const float dYaw = angleDeltaAbsDeg(imuState.yaw_deg, prevYawDeg);
            if (dRoll >= MOTION_ANGLE_DELTA_DEG ||
                dPitch >= MOTION_ANGLE_DELTA_DEG ||
                dYaw >= MOTION_ANGLE_DELTA_DEG) {
                movingNow = true;
            }
        }
        prevRollDeg = imuState.roll_deg;
        prevPitchDeg = imuState.pitch_deg;
        prevYawDeg = imuState.yaw_deg;
        hasPrevAngles = true;
    }

    const unsigned long now = millis();
    if (movingNow) {
        lastMotionMs = now;
    }
    const bool latchedMoving = (lastMotionMs != 0) && ((now - lastMotionMs) < MOTION_HOLD_MS);
    pContext->setLevelBit(SysEvents::BIT_BIKE_MOVING, latchedMoving);
}

void SensorTask::reinitDegradedSensors(unsigned long nowMs) {
    if (!imuDegraded && !canDegraded) {
        return;
    }
    if ((nowMs - lastDegradedRetryMs) < SENSOR_DEGRADED_RETRY_MS) {
        return;
    }
    lastDegradedRetryMs = nowMs;

    if (imuDegraded && pImu->begin()) {
        imuDegraded = false;
    }
    if (canDegraded && pCan->begin()) {
        canDegraded = false;
    }
}

void SensorTask::pushTelemetrySnapshot() {
    TelemetryPacket pkt = {};
    pkt.timestamp_ms = millis();

    pkt.roll_deg = imuState.roll_deg;
    pkt.pitch_deg = imuState.pitch_deg;
    pkt.yaw_deg = imuState.yaw_deg;
    pkt.quat_r = imuState.quat_r;
    pkt.quat_i = imuState.quat_i;
    pkt.quat_j = imuState.quat_j;
    pkt.quat_k = imuState.quat_k;
    pkt.acc_x = imuState.acc_x;
    pkt.acc_y = imuState.acc_y;
    pkt.acc_z = imuState.acc_z;

    pkt.lat = gnssState.lat;
    pkt.lon = gnssState.lon;
    pkt.gps_speed_kmh = gnssState.gps_speed_kmh;
    pkt.altitude_m = gnssState.altitude_m;
    pkt.sats = gnssState.sats;
    pkt.gps_valid = gnssState.gps_valid;
    pkt.gps_new = gpsNewSinceLastPush;

    pkt.rpm = canState.rpm;
    pkt.can_speed_kmh = canState.can_speed_kmh;
    pkt.gear = canState.gear;
    pkt.throttle_pct = canState.throttle_pct;
    pkt.engine_load_pct = canState.engine_load_pct;
    pkt.coolant_temp_c = canState.coolant_temp_c;
    pkt.iat_temp_c = canState.iat_temp_c;
    pkt.baro_kpa = canState.baro_kpa;
    pkt.ecu_voltage_v = canState.ecu_voltage_v;

    pContext->sendTelemetry(pkt);
}

float SensorTask::angleDeltaAbsDeg(float a, float b) {
    float diff = a - b;
    while (diff > 180.0f) {
        diff -= 360.0f;
    }
    while (diff < -180.0f) {
        diff += 360.0f;
    }
    return std::fabs(diff);
}
