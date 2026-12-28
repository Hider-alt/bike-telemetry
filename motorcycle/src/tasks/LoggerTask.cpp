#include "LoggerTask.h"
#include <cstdio>
#include <cstring>
#include "kernel/Logger.h"

LoggerTask::LoggerTask(HWPlatform* pHWPlatform, Context* pContext)
    : state(CLOSED),
      pSd(pHWPlatform->getSdStorage()),
      pContext(pContext),
      sdBuf{},
      bufIdx(0),
      dirtySinceSync(false),
      lastSyncMs(0),
      lastRecoveryMs(0) {
    setState(CLOSED);
}

void LoggerTask::run() {
    for (;;) {
        switch (state) {
            case CLOSED:
                handleClosed();
                break;

            case LOGGING:
                handleLogging();
                break;

            case CLOSING:
                handleClosing();
                break;

            case SD_ERROR:
                handleSdError();
                break;
        }
    }
}

void LoggerTask::handleClosed() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[LOG] CLOSED"));
    }

    // Wait until SupervisorTask requests a new logging session
    pContext->waitBits(SysEvents::CMD_START_LOG, true, false, portMAX_DELAY);
    pContext->clearBits(SysEvents::EVT_SD_CLOSED | SysEvents::EVT_SD_ERROR);

    bufIdx = 0;
    dirtySinceSync = false;
    if (openSessionFile()) {
        lastSyncMs = millis();
        setState(LOGGING);
    } else {
        lastRecoveryMs = millis();
        pContext->setBits(SysEvents::EVT_SD_ERROR);
        setState(SD_ERROR);
    }
}

void LoggerTask::handleLogging() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[LOG] LOGGING"));
    }

    TelemetryPacket pkt = {};
    if (pContext->receiveTelemetry(pkt, pdMS_TO_TICKS(100))) {
        if (!appendPacketToBuffer(pkt)) {
            pContext->setBits(SysEvents::EVT_SD_ERROR);
            lastRecoveryMs = millis();
            setState(SD_ERROR);
            return;
        }
    }

    const unsigned long now = millis();
    if ((now - lastSyncMs) >= SD_SYNC_INTERVAL_MS) {
        if (bufIdx > 0 && !flushBufferToSd()) {
            pContext->setBits(SysEvents::EVT_SD_ERROR);
            lastRecoveryMs = now;
            setState(SD_ERROR);
            return;
        }
        if (dirtySinceSync) {
            if (!pSd->syncLog()) {
                Logger.log(F("[LOG] Periodic sync failed"));
                pContext->setBits(SysEvents::EVT_SD_ERROR);
                lastRecoveryMs = now;
                setState(SD_ERROR);
                return;
            }
            dirtySinceSync = false;
        }
        lastSyncMs = now;
    }

    if (pContext->consumeBit(SysEvents::CMD_STOP_LOG)) {
        setState(CLOSING);
    }
}

void LoggerTask::handleClosing() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[LOG] CLOSING - draining queue"));
    }

    TelemetryPacket pkt = {};
    bool writeOk = true;
    while (pContext->receiveTelemetry(pkt, 0)) {
        if (!appendPacketToBuffer(pkt)) {
            writeOk = false;
            break;
        }
    }

    if (writeOk && bufIdx > 0) {
        writeOk = flushBufferToSd();
    }
    if (writeOk && dirtySinceSync) {
        pSd->syncLog();
    }

    pSd->closeLog();
    bufIdx = 0;
    dirtySinceSync = false;
    pContext->clearBits(SysEvents::EVT_SD_ERROR);
    pContext->setBits(SysEvents::EVT_SD_CLOSED);
    setState(CLOSED);
}

void LoggerTask::handleSdError() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[LOG] SD_ERROR - discarding telemetry until remount"));
    }

    // Drain packets so SensorTask's queue never backs up during SD outage
    TelemetryPacket discarded = {};
    pContext->receiveTelemetry(discarded, pdMS_TO_TICKS(100));

    if (pContext->consumeBit(SysEvents::CMD_STOP_LOG)) {
        pSd->closeLog();
        bufIdx = 0;
        dirtySinceSync = false;
        pContext->setBits(SysEvents::EVT_SD_CLOSED);
        setState(CLOSED);
        return;
    }

    const unsigned long now = millis();
    if ((now - lastRecoveryMs) >= SD_RECOVERY_BACKOFF_MS) {
        lastRecoveryMs = now;
        pSd->closeLog();
        pSd->unmount();

        if (pSd->mount() &&
            (pSd->reopenCurrentLogFile() || openSessionFile())) {
            bufIdx = 0;
            dirtySinceSync = false;
            lastSyncMs = millis();
            pContext->clearBits(SysEvents::EVT_SD_ERROR);
            Logger.log(F("[LOG] SD recovered - resuming LOGGING"));
            setState(LOGGING);
        }
    }
}

void LoggerTask::setState(State s) {
    state = s;
    onStateChanged();
}

bool LoggerTask::openSessionFile() {
    if (!pSd->mount()) {
        return false;
    }
    char path[64];
    return pSd->openNextLogFile(TELEMETRY_CSV_HEADER, path, sizeof(path));
}

bool LoggerTask::appendPacketToBuffer(const TelemetryPacket& pkt) {
    char lineBuf[SD_LINE_BUFFER_SIZE];
    const int len = snprintf(
        lineBuf,
        sizeof(lineBuf),
        "%lu,%.2f,%.2f,%.2f,%.5f,%.5f,%.5f,%.5f,%.3f,%.3f,%.3f,"
        "%.7f,%.7f,%.2f,%.2f,%u,%u,%u,"
        "%u,%.2f,%u,%.2f,%.2f,%.1f,%.1f,%u,%.3f\n",
        static_cast<unsigned long>(pkt.timestamp_ms),
        pkt.roll_deg, pkt.pitch_deg, pkt.yaw_deg,
        pkt.quat_r, pkt.quat_i, pkt.quat_j, pkt.quat_k,
        pkt.acc_x, pkt.acc_y, pkt.acc_z,
        pkt.lat, pkt.lon, pkt.gps_speed_kmh, pkt.altitude_m,
        static_cast<unsigned>(pkt.sats),
        pkt.gps_valid ? 1U : 0U,
        pkt.gps_new ? 1U : 0U,
        static_cast<unsigned>(pkt.rpm),
        pkt.can_speed_kmh,
        static_cast<unsigned>(pkt.gear),
        pkt.throttle_pct,
        pkt.engine_load_pct,
        pkt.coolant_temp_c,
        pkt.iat_temp_c,
        static_cast<unsigned>(pkt.baro_kpa),
        pkt.ecu_voltage_v
    );

    if (len <= 0 || static_cast<size_t>(len) >= sizeof(lineBuf)) {
        return true; // Skip malformed/truncated line without tearing down the session
    }

    const size_t lineLen = static_cast<size_t>(len);
    // Flush complete buffered lines before appending so writes always terminate on '\n'
    if (bufIdx + lineLen > sizeof(sdBuf)) {
        if (!flushBufferToSd()) {
            return false;
        }
    }

    memcpy(sdBuf + bufIdx, lineBuf, lineLen);
    bufIdx += lineLen;
    return true;
}

bool LoggerTask::flushBufferToSd() {
    if (bufIdx == 0) {
        return true;
    }
    if (!pSd->writeRaw(sdBuf, bufIdx)) {
        Logger.log(F("[LOG] SD write failed"));
        return false;
    }
    bufIdx = 0;
    dirtySinceSync = true;
    return true;
}
