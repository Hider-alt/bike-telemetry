#include "Bno085Imu.h"
#include <Wire.h>
#include <cmath>
#include <sh2.h>
#include "config.h"
#include "kernel/Logger.h"

Bno085Imu::Bno085Imu(int sdaPin,
                     int sclPin,
                     int intPin,
                     uint8_t primaryAddr,
                     uint8_t fallbackAddr,
                     uint32_t i2cClockHz,
                     uint32_t reportIntervalUs)
    : sdaPin(sdaPin),
      sclPin(sclPin),
      intPin(intPin),
      primaryAddr(primaryAddr),
      fallbackAddr(fallbackAddr),
      activeAddr(0),
      i2cClockHz(i2cClockHz),
      reportIntervalUs(reportIntervalUs),
      wireStarted(false),
      online(false),
      sensorValue{} {}

bool Bno085Imu::begin() {
    if (!wireStarted) {
        Wire.begin(sdaPin, sclPin, i2cClockHz);
        Wire.setTimeOut(20);
        wireStarted = true;
    }

    if (bno08x.begin_I2C(primaryAddr, &Wire)) {
        activeAddr = primaryAddr;
    } else if (bno08x.begin_I2C(fallbackAddr, &Wire)) {
        activeAddr = fallbackAddr;
    } else {
        online = false;
        Logger.log(F("[IMU] BNO085 not found at 0x4B/0x4A"));
        return false;
    }

    if (!enableReports()) {
        online = false;
        return false;
    }

    online = true;
    Logger.log(String(F("[IMU] BNO085 online at 0x")) + String(activeAddr, HEX));
    return true;
}

bool Bno085Imu::recover() {
    // Fast path when the sensor stayed on the bus and only experienced an internal reset
    if (online && enableReports()) {
        Logger.log(F("[IMU] Reports restored after reset"));
        return true;
    }

    // Full path: clear potentially wedged SDA line and re-probe the bus
    recoverI2cBus();
    Wire.end();
    wireStarted = false;
    return begin();
}

ImuStatus Bno085Imu::update(ImuData& out) {
    if (!online) {
        return ImuStatus::OK;
    }

    if (bno08x.wasReset()) {
        Logger.log(F("[IMU] Reset detected"));
        return ImuStatus::NEEDS_RECOVERY;
    }

    for (int i = 0; i < BNO08X_MAX_EVENTS_PER_TICK; ++i) {
        if (!bno08x.getSensorEvent(&sensorValue)) {
            break;
        }

        switch (sensorValue.sensorId) {
            case SH2_GAME_ROTATION_VECTOR: {
                const auto& grv = sensorValue.un.gameRotationVector;
                out.quat_r = grv.real;
                out.quat_i = grv.i;
                out.quat_j = grv.j;
                out.quat_k = grv.k;
                quaternionToEulerDeg(
                    out.quat_r, out.quat_i, out.quat_j, out.quat_k,
                    out.roll_deg, out.pitch_deg, out.yaw_deg
                );
                out.has_orientation = true;
                break;
            }
            case SH2_LINEAR_ACCELERATION: {
                const auto& acc = sensorValue.un.linearAcceleration;
                out.acc_x = acc.x;
                out.acc_y = acc.y;
                out.acc_z = acc.z;
                out.has_accel = true;
                break;
            }
            default:
                break;
        }
    }

    return ImuStatus::OK;
}

bool Bno085Imu::tare() {
    if (!online) {
        Logger.log(F("[IMU] Tare aborted: sensor offline"));
        return false;
    }

    const int tareStatus = sh2_setTareNow(
        SH2_TARE_X | SH2_TARE_Y | SH2_TARE_Z,
        SH2_TARE_BASIS_GAMING_ROTATION_VECTOR
    );
    if (tareStatus != SH2_OK) {
        Logger.log(String(F("[IMU] sh2_setTareNow failed, rc=")) + String(tareStatus));
        return false;
    }

    const int persistStatus = sh2_persistTare();
    if (persistStatus != SH2_OK) {
        Logger.log(String(F("[IMU] sh2_persistTare failed, rc=")) + String(persistStatus));
        return false;
    }

    Logger.log(F("[IMU] Tare applied and persisted"));
    return true;
}

bool Bno085Imu::prepareForSleep() {
    if (!online) {
        Logger.log(F("[IMU] Sleep prep skipped: sensor offline"));
        return false;
    }

    // Stop continuous 50 Hz reports so H_INTN stays HIGH until motion occurs
    bno08x.enableReport(SH2_GAME_ROTATION_VECTOR, 0);
    bno08x.enableReport(SH2_LINEAR_ACCELERATION, 0);

    sh2_SensorConfig_t wakeConfig = {};
    wakeConfig.changeSensitivityEnabled = false;
    wakeConfig.changeSensitivityRelative = false;
    wakeConfig.wakeupEnabled = true;
    wakeConfig.alwaysOnEnabled = true;
    wakeConfig.changeSensitivity = 0;
    wakeConfig.reportInterval_us = 100000UL;
    wakeConfig.batchInterval_us = 0;
    wakeConfig.sensorSpecific = 0;

    const int sigRc = sh2_setSensorConfig(SH2_SIGNIFICANT_MOTION, &wakeConfig);
    if (sigRc != SH2_OK) {
        Logger.log(String(F("[IMU] Failed to enable SH2_SIGNIFICANT_MOTION, rc=")) + String(sigRc));
        return false;
    }

    // Drain queued reports so H_INTN deasserts HIGH before entering sleep
    const unsigned long drainStart = millis();
    for (int i = 0; i < 32 && (millis() - drainStart) < 100UL; ++i) {
        const bool gotEvent = bno08x.getSensorEvent(&sensorValue);
        if (!gotEvent && (intPin < 0 || digitalRead(intPin) == HIGH)) {
            break;
        }
        delay(2);
    }

    const int sleepRc = sh2_devSleep();
    if (sleepRc != SH2_OK) {
        Logger.log(String(F("[IMU] sh2_devSleep failed, rc=")) + String(sleepRc));
        return false;
    }

    delay(20);
    if (intPin >= 0) {
        for (int i = 0; i < 8 && digitalRead(intPin) == LOW; ++i) {
            sh2_service();
            delay(2);
        }
    }

    Logger.log(F("[IMU] Wake-on-motion armed (SH2_SIGNIFICANT_MOTION) and hub asleep"));
    return true;
}

bool Bno085Imu::isOnline() const {
    return online;
}

bool Bno085Imu::enableReports() {
    // Ensure one-shot wake-on-motion is disabled during normal 50 Hz operation
    bno08x.enableReport(SH2_SIGNIFICANT_MOTION, 0);

    // Game Rotation Vector omits the magnetometer to avoid alternator magnetic interference
    const bool grvOk = bno08x.enableReport(SH2_GAME_ROTATION_VECTOR, reportIntervalUs);
    const bool accOk = bno08x.enableReport(SH2_LINEAR_ACCELERATION, reportIntervalUs);
    if (!grvOk || !accOk) {
        Logger.log(F("[IMU] Failed to enable BNO085 SH-2 reports"));
        return false;
    }
    return true;
}

void Bno085Imu::recoverI2cBus() {
    // Toggle SCL up to 9 times to release a slave holding SDA low mid-transaction
    pinMode(sdaPin, INPUT_PULLUP);
    pinMode(sclPin, OUTPUT);
    digitalWrite(sclPin, HIGH);
    delayMicroseconds(10);

    for (int i = 0; i < 9 && digitalRead(sdaPin) == LOW; ++i) {
        digitalWrite(sclPin, LOW);
        delayMicroseconds(10);
        digitalWrite(sclPin, HIGH);
        delayMicroseconds(10);
    }

    // Generate a STOP condition
    pinMode(sdaPin, OUTPUT);
    digitalWrite(sdaPin, LOW);
    delayMicroseconds(10);
    digitalWrite(sclPin, HIGH);
    delayMicroseconds(10);
    digitalWrite(sdaPin, HIGH);
    delayMicroseconds(10);
}

void Bno085Imu::quaternionToEulerDeg(float qr,
                                     float qi,
                                     float qj,
                                     float qk,
                                     float& rollDeg,
                                     float& pitchDeg,
                                     float& yawDeg) {
    constexpr float RAD_TO_DEG_F = 57.2957795f;

    const float sinr = 2.0f * (qr * qi + qj * qk);
    const float cosr = 1.0f - 2.0f * (qi * qi + qj * qj);
    rollDeg = std::atan2(sinr, cosr) * RAD_TO_DEG_F;

    float sinp = 2.0f * (qr * qj - qk * qi);
    if (sinp > 1.0f) {
        sinp = 1.0f;
    } else if (sinp < -1.0f) {
        sinp = -1.0f;
    }
    pitchDeg = std::asin(sinp) * RAD_TO_DEG_F;

    const float siny = 2.0f * (qr * qk + qi * qj);
    const float cosy = 1.0f - 2.0f * (qj * qj + qk * qk);
    yawDeg = std::atan2(siny, cosy) * RAD_TO_DEG_F;
}
