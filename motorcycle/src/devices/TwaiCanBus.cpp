#include "TwaiCanBus.h"
#include <algorithm>
#include <cmath>
#include "config.h"
#include "kernel/Logger.h"

namespace {
    constexpr uint8_t FAST_PIDS[] = { 0x0C, 0x0D, CAN_TPS_PID, 0x04 };
    constexpr uint8_t SLOW_PIDS[] = { 0x05, 0x0F, 0x42, 0x33 };
    constexpr uint8_t FAST_PID_COUNT = std::size(FAST_PIDS);
    constexpr uint8_t SLOW_PID_COUNT = std::size(SLOW_PIDS);
    constexpr uint8_t OBD_PROBE_PID = 0x0C; // Engine RPM
}

TwaiCanBus::TwaiCanBus(int txPin, int rxPin, uint32_t bitrateKbps, bool listenOnly)
    : txPin(txPin),
      rxPin(rxPin),
      bitrateKbps(bitrateKbps),
      listenOnly(listenOnly),
      driverInstalled(false),
      online(false),
      cachedData{},
      obdState(ObdState::OBD_IDLE_WAIT),
      pendingPid(0),
      fastIdx(0),
      slowIdx(0),
      fastCyclesCompleted(0),
      consecutiveMisses(0),
      hasSentRequest(false),
      hasValidRx(false),
      isOfflineProbe(false),
      offlineLogged(false),
      busOffLogged(false),
      recoveryInProgress(false),
      reqSentMs(0),
      lastValidRxMs(0),
      lastProbeMs(0),
      simStartMs(0) {}

bool TwaiCanBus::begin() {
#ifdef DEBUG_SIMULATE_ENGINE
    cachedData = {};
    resetSchedulerState();
    simStartMs = millis();
    online = true;
    Logger.log(F("[CAN] DEBUG_SIMULATE_ENGINE enabled (virtual CAN active)"));
    return true;
#else
    if (driverInstalled) {
        twai_stop();
        twai_driver_uninstall();
        driverInstalled = false;
        online = false;
    }

    cachedData = {};
    resetSchedulerState();

    const twai_mode_t mode = listenOnly ? TWAI_MODE_LISTEN_ONLY : TWAI_MODE_NORMAL;
    twai_general_config_t gConfig = TWAI_GENERAL_CONFIG_DEFAULT(
        static_cast<gpio_num_t>(txPin),
        static_cast<gpio_num_t>(rxPin),
        mode
    );
    gConfig.rx_queue_len = CAN_RX_QUEUE_LEN;
    gConfig.tx_queue_len = CAN_TX_QUEUE_LEN;

    const twai_timing_config_t tConfig = buildTimingConfig(bitrateKbps);
    const twai_filter_config_t fConfig = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    esp_err_t err = twai_driver_install(&gConfig, &tConfig, &fConfig);
    if (err != ESP_OK) {
        Logger.log(String(F("[CAN] twai_driver_install failed: ")) + String(esp_err_to_name(err)));
        return false;
    }
    driverInstalled = true;

    err = twai_start();
    if (err != ESP_OK) {
        Logger.log(String(F("[CAN] twai_start failed: ")) + String(esp_err_to_name(err)));
        twai_driver_uninstall();
        driverInstalled = false;
        return false;
    }

    online = true;
    Logger.log(
        String(F("[CAN] TWAI online at ")) + String(bitrateKbps) +
        (listenOnly ? F(" kbps (LISTEN_ONLY)") : F(" kbps (NORMAL, active OBD-II)"))
    );
    return true;
#endif
}

bool TwaiCanBus::recover() {
#ifdef DEBUG_SIMULATE_ENGINE
    online = true;
    return true;
#else
    if (!driverInstalled) {
        return begin();
    }

    twai_status_info_t status = {};
    if (twai_get_status_info(&status) != ESP_OK) {
        return begin();
    }

    switch (status.state) {
        case TWAI_STATE_BUS_OFF:
            Logger.log(F("[CAN] Initiating Bus-Off recovery"));
            twai_initiate_recovery();
            return false; // Wait for RECOVERING -> STOPPED on the next backoff tick
        case TWAI_STATE_RECOVERING:
            return false;
        case TWAI_STATE_STOPPED: {
            const esp_err_t err = twai_start();
            if (err == ESP_OK) {
                online = true;
                recoveryInProgress = false;
                lastProbeMs = millis();
                Logger.log(F("[CAN] TWAI restarted after recovery"));
                return true;
            }
            return false;
        }
        case TWAI_STATE_RUNNING:
            online = true;
            recoveryInProgress = false;
            return true;
        default:
            return begin();
    }
#endif
}

CanStatus TwaiCanBus::update(CanData& out) {
#ifdef DEBUG_SIMULATE_ENGINE
    updateSimulated(cachedData);
    out = cachedData;
    return CanStatus::OK;
#else
    const unsigned long nowMs = millis();

    if (!driverInstalled) {
        applyEngineState(nowMs);
        out = cachedData;
        return CanStatus::OK;
    }

    twai_status_info_t status = {};
    if (twai_get_status_info(&status) != ESP_OK) {
        online = false;
        applyEngineState(nowMs);
        out = cachedData;
        Logger.log(F("[CAN] twai_get_status_info failed"));
        return CanStatus::NEEDS_RECOVERY;
    }

    if (listenOnly) {
        if (status.state == TWAI_STATE_BUS_OFF || status.state == TWAI_STATE_STOPPED) {
            online = false;
            applyEngineState(nowMs);
            out = cachedData;
            Logger.log(F("[CAN] Bus fault detected"));
            return CanStatus::NEEDS_RECOVERY;
        }
        online = true;
        stepPassiveRx(nowMs);
        applyEngineState(nowMs);
        out = cachedData;
        return CanStatus::OK;
    }

    if (!handleBusState(status, nowMs)) {
        applyEngineState(nowMs);
        out = cachedData;
        return CanStatus::NEEDS_RECOVERY;
    }

    if (status.state == TWAI_STATE_RUNNING) {
        stepObdScheduler(status, nowMs);
    }

    applyEngineState(nowMs);
    out = cachedData;
    return CanStatus::OK;
#endif
}

bool TwaiCanBus::isOnline() const {
    return online;
}

twai_timing_config_t TwaiCanBus::buildTimingConfig(uint32_t bitrateKbps) {
    switch (bitrateKbps) {
        case 250:
            return TWAI_TIMING_CONFIG_250KBITS();
        case 1000:
            return TWAI_TIMING_CONFIG_1MBITS();
        case 500:
        default:
            return TWAI_TIMING_CONFIG_500KBITS();
    }
}

bool TwaiCanBus::isObdResponseFrame(const twai_message_t& msg) {
    return !msg.extd &&
           msg.identifier >= CAN_OBD_RX_MIN_ID &&
           msg.identifier <= CAN_OBD_RX_MAX_ID;
}

bool TwaiCanBus::isNegativeMode01Response(const twai_message_t& msg) {
    return msg.data_length_code >= 4 &&
           (msg.data[0] & 0xF0U) == 0x00U &&
           msg.data[0] >= 3U &&
           msg.data[1] == 0x7F &&
           msg.data[2] == 0x01;
}

void TwaiCanBus::resetSchedulerState() {
    obdState = ObdState::OBD_IDLE_WAIT;
    pendingPid = 0;
    fastIdx = 0;
    slowIdx = 0;
    fastCyclesCompleted = 0;
    consecutiveMisses = 0;
    hasSentRequest = false;
    hasValidRx = false;
    isOfflineProbe = false;
    offlineLogged = false;
    busOffLogged = false;
    recoveryInProgress = false;
    reqSentMs = 0;
    lastValidRxMs = 0;
    lastProbeMs = 0;
}

bool TwaiCanBus::handleBusState(const twai_status_info_t& status, unsigned long nowMs) {
    switch (status.state) {
        case TWAI_STATE_RUNNING:
            online = true;
            recoveryInProgress = false;
            return true;

        case TWAI_STATE_BUS_OFF: {
            online = false;
            enterOfflineBackoff(nowMs, isOfflineProbe);
            if (!recoveryInProgress) {
                if (!busOffLogged) {
                    busOffLogged = true;
                    Logger.log(F("[CAN] Bus-Off detected - initiating controlled recovery"));
                }
                const esp_err_t err = twai_initiate_recovery();
                if (err != ESP_OK) {
                    Logger.log(String(F("[CAN] twai_initiate_recovery failed: ")) + String(esp_err_to_name(err)));
                    return false;
                }
                recoveryInProgress = true;
            }
            return true;
        }

        case TWAI_STATE_RECOVERING:
            online = false;
            obdState = ObdState::OBD_OFFLINE_BACKOFF;
            isOfflineProbe = false;
            return true;

        case TWAI_STATE_STOPPED: {
            online = false;
            if (!recoveryInProgress && obdState != ObdState::OBD_OFFLINE_BACKOFF) {
                Logger.log(F("[CAN] Unexpected TWAI_STATE_STOPPED"));
                return false;
            }
            const esp_err_t err = twai_start();
            if (err != ESP_OK) {
                recoveryInProgress = false;
                Logger.log(String(F("[CAN] twai_start failed during recovery: ")) + String(esp_err_to_name(err)));
                return false;
            }
            online = true;
            recoveryInProgress = false;
            lastProbeMs = nowMs;
            obdState = ObdState::OBD_OFFLINE_BACKOFF;
            Logger.log(F("[CAN] TWAI restarted after recovery"));
            return true;
        }

        default:
            online = false;
            return false;
    }
}

void TwaiCanBus::stepPassiveRx(unsigned long nowMs) {
    twai_message_t rxMsg = {};
    int drained = 0;
    while (drained < CAN_MAX_FRAMES_PER_TICK && twai_receive(&rxMsg, 0) == ESP_OK) {
        ++drained;
        if (rxMsg.rtr) {
            continue;
        }
        if (isObdResponseFrame(rxMsg)) {
            uint8_t decodedPid = 0;
            if (decodeObd2Response(rxMsg, decodedPid, cachedData)) {
                hasValidRx = true;
                lastValidRxMs = nowMs;
            }
        } else {
            decodeBikeProprietaryFrame(rxMsg, cachedData);
            hasValidRx = true;
            lastValidRxMs = nowMs;
        }
    }
}

void TwaiCanBus::stepObdScheduler(const twai_status_info_t& status, unsigned long nowMs) {
    switch (obdState) {
        case ObdState::OBD_IDLE_WAIT: {
            // Drain any unexpected/stray frames before issuing the next request
            twai_message_t rxMsg = {};
            int drained = 0;
            while (drained < CAN_MAX_FRAMES_PER_TICK && twai_receive(&rxMsg, 0) == ESP_OK) {
                ++drained;
                if (rxMsg.rtr) {
                    continue;
                }
                if (!isObdResponseFrame(rxMsg)) {
                    decodeBikeProprietaryFrame(rxMsg, cachedData);
                }
            }

            const bool intervalElapsed = !hasSentRequest || ((nowMs - reqSentMs) >= CAN_POLL_MIN_INTERVAL_MS);
            if (!intervalElapsed || status.msgs_to_tx > 0) {
                break;
            }

            const uint8_t nextPid = selectNextPid();
            if (sendObdRequest(nextPid, nowMs)) {
                isOfflineProbe = false;
                obdState = ObdState::OBD_WAITING_RESPONSE;
            } else {
                reqSentMs = nowMs;
                hasSentRequest = true;
                if (consecutiveMisses < CAN_OFFLINE_MAX_MISSES) {
                    ++consecutiveMisses;
                }
                if (consecutiveMisses >= CAN_OFFLINE_MAX_MISSES) {
                    enterOfflineBackoff(nowMs, false);
                }
            }
            break;
        }

        case ObdState::OBD_WAITING_RESPONSE: {
            bool completedWithValid = false;
            bool completedWithNrc = false;
            twai_message_t rxMsg = {};
            int drained = 0;

            while (drained < CAN_MAX_FRAMES_PER_TICK && twai_receive(&rxMsg, 0) == ESP_OK) {
                ++drained;
                if (rxMsg.rtr) {
                    continue;
                }

                if (isObdResponseFrame(rxMsg)) {
                    if (isNegativeMode01Response(rxMsg)) {
                        if (!completedWithValid) {
                            completedWithNrc = true;
                        }
                        continue;
                    }
                    if (!completedWithValid &&
                        rxMsg.data_length_code >= 4 &&
                        rxMsg.data[1] == 0x41 &&
                        rxMsg.data[2] == pendingPid) {
                        uint8_t decodedPid = 0;
                        if (decodeObd2Response(rxMsg, decodedPid, cachedData)) {
                            completedWithValid = true;
                        }
                    }
                    continue;
                }

                decodeBikeProprietaryFrame(rxMsg, cachedData);
            }

            if (completedWithValid) {
                hasValidRx = true;
                lastValidRxMs = nowMs;
                onEcuOnline();
            } else if (completedWithNrc) {
                // Cleanly abort this PID slot on Mode 0x01 NRC; wait for next interval slot
                onEcuOnline();
            } else if ((nowMs - reqSentMs) >= CAN_OBD_RESPONSE_TIMEOUT_MS) {
                if (consecutiveMisses < CAN_OFFLINE_MAX_MISSES) {
                    ++consecutiveMisses;
                }
                if (isOfflineProbe || consecutiveMisses >= CAN_OFFLINE_MAX_MISSES) {
                    enterOfflineBackoff(nowMs, isOfflineProbe);
                } else {
                    obdState = ObdState::OBD_IDLE_WAIT;
                }
            }
            break;
        }

        case ObdState::OBD_OFFLINE_BACKOFF: {
            bool wokeUp = false;
            twai_message_t rxMsg = {};
            int drained = 0;

            while (drained < CAN_MAX_FRAMES_PER_TICK && twai_receive(&rxMsg, 0) == ESP_OK) {
                ++drained;
                if (rxMsg.rtr) {
                    continue;
                }

                if (isObdResponseFrame(rxMsg)) {
                    uint8_t decodedPid = 0;
                    if (decodeObd2Response(rxMsg, decodedPid, cachedData)) {
                        hasValidRx = true;
                        lastValidRxMs = nowMs;
                        wokeUp = true;
                    }
                } else {
                    decodeBikeProprietaryFrame(rxMsg, cachedData);
                }
            }

            if (wokeUp) {
                onEcuOnline();
                break;
            }

            if (status.msgs_to_tx == 0 && (nowMs - lastProbeMs) >= CAN_OFFLINE_PROBE_INTERVAL_MS) {
                lastProbeMs = nowMs;
                if (sendObdRequest(OBD_PROBE_PID, nowMs)) {
                    isOfflineProbe = true;
                    obdState = ObdState::OBD_WAITING_RESPONSE;
                }
            }
            break;
        }
    }
}

void TwaiCanBus::enterOfflineBackoff(unsigned long nowMs, bool fromProbe) {
    if (!fromProbe) {
        lastProbeMs = nowMs;
        fastIdx = 0;
        slowIdx = 0;
        fastCyclesCompleted = 0;
        twai_clear_transmit_queue();
    }
    isOfflineProbe = false;
    obdState = ObdState::OBD_OFFLINE_BACKOFF;
    if (!offlineLogged) {
        offlineLogged = true;
        Logger.log(F("[CAN] ECU offline - entering backoff"));
    }
}

void TwaiCanBus::onEcuOnline() {
    if (offlineLogged) {
        Logger.log(F("[CAN] ECU online - resuming active OBD-II polling"));
    }
    consecutiveMisses = 0;
    isOfflineProbe = false;
    offlineLogged = false;
    busOffLogged = false;
    obdState = ObdState::OBD_IDLE_WAIT;
}

uint8_t TwaiCanBus::selectNextPid() {
    if (fastCyclesCompleted >= CAN_SLOW_PID_EVERY_N_FAST_CYCLES) {
        fastCyclesCompleted = 0;
        const uint8_t pid = SLOW_PIDS[slowIdx];
        slowIdx = static_cast<uint8_t>((slowIdx + 1U) % SLOW_PID_COUNT);
        return pid;
    }

    const uint8_t pid = FAST_PIDS[fastIdx];
    fastIdx = static_cast<uint8_t>((fastIdx + 1U) % FAST_PID_COUNT);
    if (fastIdx == 0U) {
        ++fastCyclesCompleted;
    }
    return pid;
}

bool TwaiCanBus::sendObdRequest(uint8_t pid, unsigned long nowMs) {
    twai_message_t txMsg = {};
    txMsg.extd = 0;
    txMsg.rtr = 0;
    txMsg.ss = 1; // Single-shot prevents retry storms when ignition/ACK is absent
    txMsg.identifier = CAN_OBD_TX_ID;
    txMsg.data_length_code = 8;
    txMsg.data[0] = 0x02;
    txMsg.data[1] = 0x01;
    txMsg.data[2] = pid;
    txMsg.data[3] = 0xFF;
    txMsg.data[4] = 0xFF;
    txMsg.data[5] = 0xFF;
    txMsg.data[6] = 0xFF;
    txMsg.data[7] = 0xFF;

    if (twai_transmit(&txMsg, 0) != ESP_OK) {
        return false;
    }

    pendingPid = pid;
    reqSentMs = nowMs;
    hasSentRequest = true;
    return true;
}

bool TwaiCanBus::decodeObd2Response(const twai_message_t& msg, uint8_t& outPid, CanData& out) {
    // Standard single-frame ISO 15765-4 response: [len, 0x41, PID, A, B, ...]
    if (msg.data_length_code < 4 || (msg.data[0] & 0xF0U) != 0x00U || msg.data[0] < 3U || msg.data[1] != 0x41) {
        return false;
    }

    const uint8_t pid = msg.data[2];
    const uint8_t a = msg.data[3];
    const uint8_t b = (msg.data_length_code >= 5) ? msg.data[4] : 0;

    switch (pid) {
        case 0x0C: // Engine RPM
            if (msg.data_length_code < 5 || msg.data[0] < 4U) {
                return false;
            }
            out.rpm = static_cast<uint16_t>(((static_cast<uint16_t>(a) << 8) | b) / 4);
            break;
        case 0x0D: // Vehicle speed (km/h)
            out.can_speed_kmh = static_cast<float>(a);
            break;
        case CAN_TPS_PID: // Throttle position (%) - 0x11 Absolute or 0x45 Relative
            out.throttle_pct = (static_cast<float>(a) * 100.0f) / 255.0f;
            break;
        case 0x04: // Calculated engine load (%)
            out.engine_load_pct = (static_cast<float>(a) * 100.0f) / 255.0f;
            break;
        case 0x05: // Engine coolant temperature (C)
            out.coolant_temp_c = static_cast<float>(a) - 40.0f;
            break;
        case 0x0F: // Intake air temperature (C)
            out.iat_temp_c = static_cast<float>(a) - 40.0f;
            break;
        case 0x33: // Absolute barometric pressure (kPa)
            out.baro_kpa = a;
            break;
        case 0x42: // Control module voltage (V)
            if (msg.data_length_code < 5 || msg.data[0] < 4U) {
                return false;
            }
            out.ecu_voltage_v = static_cast<float>((static_cast<uint16_t>(a) << 8) | b) / 1000.0f;
            break;
        default:
            return false;
    }

    outPid = pid;
    return true;
}

void TwaiCanBus::decodeBikeProprietaryFrame(const twai_message_t& msg, CanData& out) {
    // Extension point for motorcycle-specific Euro 5+ passive CAN frames
    // (RPM, wheel speed, gear position, TPS, coolant temperature).
    // Map manufacturer DBC IDs/bitfields here once captured from the target bike.
    (void)msg;
    (void)out;
}

void TwaiCanBus::applyEngineState(unsigned long nowMs) {
    const bool recentValid = hasValidRx && ((nowMs - lastValidRxMs) <= CAN_ENGINE_OFF_TIMEOUT_MS);
    if (!recentValid) {
        cachedData.rpm = 0;
        cachedData.can_speed_kmh = 0.0f;
        cachedData.engine_load_pct = 0.0f;
        cachedData.engine_on = false;
        return;
    }
    cachedData.engine_on = (static_cast<float>(cachedData.rpm) >= CAN_ENGINE_ON_RPM_THRESHOLD);
}

void TwaiCanBus::updateSimulated(CanData& out) {
    const unsigned long elapsed = millis() - simStartMs;
#if DEBUG_SIM_RUN_DURATION_MS > 0
    if (elapsed >= DEBUG_SIM_RUN_DURATION_MS) {
        out.rpm = 0;
        out.can_speed_kmh = 0.0f;
        out.gear = 0;
        out.throttle_pct = 0.0f;
        out.engine_load_pct = 0.0f;
        out.coolant_temp_c = 86.0f;
        out.iat_temp_c = 32.0f;
        out.baro_kpa = 101;
        out.ecu_voltage_v = 12.6f;
        out.engine_on = false;
        return;
    }
#endif

    const float t = static_cast<float>(elapsed) * 0.001f;
    const float wave = 0.5f + 0.5f * std::sin(t * 0.7f);
    out.rpm = static_cast<uint16_t>(1800.0f + wave * 6200.0f);
    out.throttle_pct = 10.0f + wave * 75.0f;
    out.engine_load_pct = 20.0f + wave * 65.0f;
    out.can_speed_kmh = 20.0f + wave * 110.0f;
    out.gear = static_cast<uint8_t>(1 + static_cast<int>(wave * 5.0f));
    out.coolant_temp_c = 65.0f + std::min(t, 25.0f);
    out.iat_temp_c = 24.0f + wave * 12.0f;
    out.baro_kpa = 101;
    out.ecu_voltage_v = 13.8f + wave * 0.6f;
    out.engine_on = true;
}
