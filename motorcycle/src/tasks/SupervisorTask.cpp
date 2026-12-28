#include "SupervisorTask.h"
#include <driver/rtc_io.h>
#include <esp_idf_version.h>
#include <esp_sleep.h>
#include "config.h"
#include "kernel/Logger.h"

SupervisorTask::SupervisorTask(HWPlatform* pHWPlatform, Context* pContext)
    : state(INIT),
      pHWPlatform(pHWPlatform),
      pButton(pHWPlatform->getButton()),
      pContext(pContext),
      lastActiveMs(0),
      btnPressStartMs(0),
      btnWasPressed(false),
      btnLongHandled(false),
      tarePending(false),
      tareStartMs(0),
      pendingApMode(false),
      abortingSync(false),
      syncTimeoutAbortSent(false),
      initReadyLogged(false) {
    setState(INIT);
}

void SupervisorTask::tick() {
    switch (state) {
        case INIT:
            handleInit();
            break;

        case ARMED:
            handleArmed();
            break;

        case LOGGING:
            handleLogging();
            break;

        case CLOSING_LOG:
            handleClosingLog();
            break;

        case WIFI_SYNC:
            handleWifiSync();
            break;

        case AP_MODE:
            handleApMode();
            break;

        case DEEP_SLEEP:
            handleDeepSleep();
            break;
    }
}

void SupervisorTask::handleInit() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SUP] INIT - waiting for sensor startup"));
    }

    const bool sensorsReady = (pContext->getBits() & SysEvents::BIT_SENSORS_READY) != 0;
    if (!sensorsReady && elapsedTimeInState() < SUPERVISOR_HW_INIT_TIMEOUT_MS) {
        return;
    }

    if (!initReadyLogged) {
        initReadyLogged = true;
        Logger.log(sensorsReady ? F("[SUP] HW OK") : F("[SUP] Sensor init timeout - starting anyway"));
    }

    // Wait for an in-flight wake tare to finish and for BTN_PIN release before sleeping
    if (tarePending) {
        handleTareEvents();
        if (!tarePending && !pButton->isRawPressed()) {
            Logger.log(F("[SUP] Wake tare finished - entering DEEP_SLEEP"));
            setState(DEEP_SLEEP);
        }
        return;
    }

    pendingApMode = false;

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
    const bool wokeFromExt1 =
        (esp_sleep_get_wakeup_causes() & (1UL << ESP_SLEEP_WAKEUP_EXT1)) != 0;
#else
    const bool wokeFromExt1 = (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1);
#endif
    const bool wokeByButton =
        wokeFromExt1 &&
        ((esp_sleep_get_ext1_wakeup_status() & (1ULL << BTN_PIN)) != 0);

    if (wokeByButton) {
        if (pButton->isRawPressed()) {
            // Keep waiting up to the tare hold threshold so a long wake press performs tare
            if (millis() < SUPERVISOR_TARE_HOLD_MS) {
                return;
            }
            Logger.log(F("[SUP] Wake long press (3s) from BTN_PIN - requesting tare before DEEP_SLEEP"));
            btnPressStartMs = 0;
            btnWasPressed = true;
            btnLongHandled = true;
            tarePending = true;
            tareStartMs = millis();
            pContext->clearBits(
                SysEvents::EVT_TARE_DONE |
                SysEvents::EVT_TARE_ERR |
                SysEvents::BIT_TELEMETRY_ACTIVE
            );
            pContext->setBits(SysEvents::CMD_TARE_BNO);
            return;
        }

        Logger.log(F("[SUP] Wake short press from BTN_PIN - entering AP_MODE (no log created)"));
        btnPressStartMs = 0;
        btnWasPressed = false;
        btnLongHandled = false;
        pContext->clearBits(
            SysEvents::EVT_AP_DONE |
            SysEvents::CMD_STOP_AP |
            SysEvents::BIT_TELEMETRY_ACTIVE
        );
        pContext->setBits(SysEvents::CMD_START_AP);
        setState(AP_MODE);
        return;
    }

    tarePending = false;
    btnPressStartMs = 0;
    btnWasPressed = pButton->isRawPressed();
    btnLongHandled = btnWasPressed; // Ignore a button already held at boot

    pContext->clearBits(
        SysEvents::EVT_SD_CLOSED |
        SysEvents::EVT_TARE_DONE |
        SysEvents::EVT_TARE_ERR |
        SysEvents::BIT_ENGINE_ON |
        SysEvents::BIT_BIKE_MOVING |
        SysEvents::BIT_TELEMETRY_ACTIVE |
        SysEvents::CMD_STOP_SAMPLING |
        SysEvents::CMD_STOP_LOG
    );
    pContext->setBits(SysEvents::CMD_START_SAMPLING);
    setState(ARMED);
}

void SupervisorTask::handleArmed() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SUP] ARMED - waiting for engine or movement"));
    }

    const EventBits_t bits = pContext->getBits();
    const bool engineOn = (bits & SysEvents::BIT_ENGINE_ON) != 0;
    const bool bikeMoving = (bits & SysEvents::BIT_BIKE_MOVING) != 0;

    if (engineOn || bikeMoving) {
        Logger.log(
            engineOn
                ? F("[SUP] Engine detected - starting log")
                : F("[SUP] Movement detected - starting log")
        );
        pContext->resetTelemetryQueue();
        pContext->clearBits(
            SysEvents::EVT_SD_CLOSED |
            SysEvents::CMD_STOP_LOG
        );
        pContext->setBits(SysEvents::CMD_START_LOG | SysEvents::BIT_TELEMETRY_ACTIVE);
        lastActiveMs = millis();
        setState(LOGGING);
        return;
    }

    if (!tarePending && elapsedTimeInState() >= SUPERVISOR_ARMED_TIMEOUT_MS) {
        Logger.log(F("[SUP] Armed timeout reached - returning to deep sleep (no log created)"));
        pContext->clearBits(SysEvents::BIT_TELEMETRY_ACTIVE);
        pContext->setBits(SysEvents::CMD_STOP_SAMPLING);
        setState(DEEP_SLEEP);
        return;
    }

    handleButtonGesture(bikeMoving);
    handleTareEvents();
}

void SupervisorTask::handleLogging() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SUP] LOGGING"));
    }

    const EventBits_t bits = pContext->getBits();
    const bool engineOn = (bits & SysEvents::BIT_ENGINE_ON) != 0;
    const bool bikeMoving = (bits & SysEvents::BIT_BIKE_MOVING) != 0;

    const unsigned long now = millis();
    if (engineOn || bikeMoving) {
        lastActiveMs = now;
    } else if ((now - lastActiveMs) >= SUPERVISOR_IDLE_TIMEOUT_MS) {
        Logger.log(F("[SUP] Idle timeout reached - stopping log"));
        pContext->clearBits(SysEvents::BIT_TELEMETRY_ACTIVE);
        pContext->setBits(SysEvents::CMD_STOP_LOG);
        setState(CLOSING_LOG);
        return;
    }

    handleButtonGesture(bikeMoving);
    handleTareEvents();
}

void SupervisorTask::handleClosingLog() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SUP] CLOSING_LOG"));
    }

    const bool bikeMoving = (pContext->getBits() & SysEvents::BIT_BIKE_MOVING) != 0;
    handleButtonGesture(bikeMoving);

    if (pContext->consumeBit(SysEvents::EVT_SD_CLOSED)) {
        if (pendingApMode) {
            pendingApMode = false;
            pContext->clearBits(
                SysEvents::EVT_AP_DONE |
                SysEvents::CMD_STOP_AP |
                SysEvents::BIT_TELEMETRY_ACTIVE
            );
            pContext->setBits(SysEvents::CMD_STOP_SAMPLING | SysEvents::CMD_START_AP);
            setState(AP_MODE);
        } else {
            pContext->clearBits(SysEvents::EVT_SYNC_DONE | SysEvents::CMD_STOP_WIRELESS);
            pContext->setBits(SysEvents::CMD_START_WIRELESS);
            abortingSync = false;
            syncTimeoutAbortSent = false;
            setState(WIFI_SYNC);
        }
    } else if (elapsedTimeInState() >= SD_CLOSE_TIMEOUT_MS) {
        Logger.log(F("[SUP] SD close timeout - skipping Wi-Fi/AP"));
        pendingApMode = false;
        setState(DEEP_SLEEP);
    }
}

void SupervisorTask::handleWifiSync() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SUP] WIFI_SYNC"));
    }

    const EventBits_t bits = pContext->getBits();
    const bool bikeMoving = (bits & SysEvents::BIT_BIKE_MOVING) != 0;
    handleButtonGesture(bikeMoving);

    const bool syncDone = pContext->consumeBit(SysEvents::EVT_SYNC_DONE);
    const bool wakeRequested =
        (bits & (SysEvents::BIT_ENGINE_ON | SysEvents::BIT_BIKE_MOVING)) != 0;

    if (!abortingSync && wakeRequested) {
        Logger.log(F("[SUP] Activity detected during Wi-Fi sync - aborting upload"));
        abortingSync = true;
        pContext->setBits(SysEvents::CMD_STOP_WIRELESS);
    } else if (!abortingSync && !syncTimeoutAbortSent && elapsedTimeInState() >= SUPERVISOR_SYNC_TIMEOUT_MS) {
        Logger.log(F("[SUP] Wi-Fi sync timeout - aborting upload"));
        syncTimeoutAbortSent = true;
        pContext->setBits(SysEvents::CMD_STOP_WIRELESS);
    }

    if (syncDone) {
        if (pendingApMode) {
            pendingApMode = false;
            abortingSync = false;
            pContext->clearBits(
                SysEvents::EVT_AP_DONE |
                SysEvents::CMD_STOP_AP |
                SysEvents::CMD_STOP_WIRELESS |
                SysEvents::BIT_TELEMETRY_ACTIVE
            );
            pContext->setBits(SysEvents::CMD_STOP_SAMPLING | SysEvents::CMD_START_AP);
            setState(AP_MODE);
        } else if (abortingSync) {
            abortingSync = false;
            pContext->clearBits(
                SysEvents::EVT_SD_CLOSED |
                SysEvents::CMD_STOP_SAMPLING |
                SysEvents::CMD_STOP_LOG |
                SysEvents::CMD_STOP_WIRELESS
            );
            pContext->setBits(
                SysEvents::CMD_START_SAMPLING |
                SysEvents::CMD_START_LOG |
                SysEvents::BIT_TELEMETRY_ACTIVE
            );
            lastActiveMs = millis();
            setState(LOGGING);
        } else {
            setState(DEEP_SLEEP);
        }
    }
}

void SupervisorTask::handleApMode() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SUP] AP_MODE"));
    }

    handleButtonGesture(false);

    if (pContext->consumeBit(SysEvents::EVT_AP_DONE)) {
        pContext->clearBits(SysEvents::CMD_STOP_AP);
        setState(DEEP_SLEEP);
    }
}

void SupervisorTask::handleDeepSleep() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[SUP] DEEP_SLEEP"));
        pContext->clearBits(SysEvents::EVT_IMU_SLEEP_READY | SysEvents::BIT_TELEMETRY_ACTIVE);
        pContext->setBits(SysEvents::CMD_STOP_SAMPLING | SysEvents::CMD_PREPARE_SLEEP);
        return;
    }

    if (pContext->consumeBit(SysEvents::EVT_IMU_SLEEP_READY)) {
        Logger.log(F("[SUP] IMU sleep prep finished"));
    } else if (elapsedTimeInState() >= SUPERVISOR_SLEEP_PREP_TIMEOUT_MS) {
        Logger.log(F("[SUP] IMU sleep prep timeout - entering deep sleep anyway"));
        pContext->clearBits(SysEvents::CMD_PREPARE_SLEEP);
    } else {
        return;
    }

    enterDeepSleep();
}

void SupervisorTask::setState(State s) {
    state = s;
    onStateChanged();
}

void SupervisorTask::handleButtonGesture(bool bikeMoving) {
    const bool pressed = pButton->isRawPressed();
    const unsigned long now = millis();

    if (pressed) {
        if (!btnWasPressed) {
            btnWasPressed = true;
            btnPressStartMs = now;
            btnLongHandled = false;
        }

        const unsigned long heldMs = now - btnPressStartMs;
        if (!btnLongHandled && heldMs >= SUPERVISOR_TARE_HOLD_MS) {
            // Latch so releasing after a long press never fires a short click
            btnLongHandled = true;
            if ((state == ARMED || state == LOGGING) && !bikeMoving && !tarePending) {
                Logger.log(F("[SUP] Tare button held 3s while stopped - requesting BNO085 tare"));
                pContext->clearBits(SysEvents::EVT_TARE_DONE | SysEvents::EVT_TARE_ERR);
                pContext->setBits(SysEvents::CMD_TARE_BNO);
                tarePending = true;
                tareStartMs = now;
            }
        }
    } else if (btnWasPressed) {
        const unsigned long heldMs = now - btnPressStartMs;
        if (!btnLongHandled &&
            heldMs >= SUPERVISOR_BTN_SHORT_MIN_MS &&
            heldMs <= SUPERVISOR_BTN_SHORT_MAX_MS) {
            onShortClick(bikeMoving);
        }
        btnWasPressed = false;
        btnPressStartMs = 0;
        btnLongHandled = false;
    }
}

void SupervisorTask::onShortClick(bool bikeMoving) {
    switch (state) {
        case AP_MODE:
            Logger.log(F("[SUP] Short click in AP_MODE - stopping Access Point"));
            pContext->setBits(SysEvents::CMD_STOP_AP);
            break;

        case ARMED:
            if (!bikeMoving) {
                Logger.log(F("[SUP] Short click in ARMED - stopping sampling for AP mode"));
                pContext->clearBits(
                    SysEvents::EVT_AP_DONE |
                    SysEvents::CMD_STOP_AP |
                    SysEvents::BIT_TELEMETRY_ACTIVE
                );
                pContext->setBits(SysEvents::CMD_STOP_SAMPLING | SysEvents::CMD_START_AP);
                setState(AP_MODE);
            }
            break;

        case LOGGING:
            if (!bikeMoving) {
                Logger.log(F("[SUP] Short click in LOGGING - closing SD for AP mode"));
                pendingApMode = true;
                pContext->clearBits(SysEvents::BIT_TELEMETRY_ACTIVE);
                pContext->setBits(SysEvents::CMD_STOP_SAMPLING | SysEvents::CMD_STOP_LOG);
                setState(CLOSING_LOG);
            }
            break;

        case CLOSING_LOG:
            if (!bikeMoving && !pendingApMode) {
                Logger.log(F("[SUP] Short click in CLOSING_LOG - switching to AP mode after close"));
                pendingApMode = true;
            }
            break;

        case WIFI_SYNC:
            if (!pendingApMode) {
                Logger.log(F("[SUP] Short click in WIFI_SYNC - switching to AP mode"));
                pendingApMode = true;
                abortingSync = true;
                pContext->setBits(SysEvents::CMD_STOP_WIRELESS);
            }
            break;

        default:
            break;
    }
}

void SupervisorTask::handleTareEvents() {
    if (pContext->consumeBit(SysEvents::EVT_TARE_DONE)) {
        tarePending = false;
        Logger.log(F("[SUP] BNO085 tare completed"));
        return;
    }
    if (pContext->consumeBit(SysEvents::EVT_TARE_ERR)) {
        tarePending = false;
        Logger.log(F("[SUP] BNO085 tare FAILED"));
        return;
    }
    if (tarePending && (millis() - tareStartMs) >= SUPERVISOR_TARE_TIMEOUT_MS) {
        tarePending = false;
        Logger.log(F("[SUP] BNO085 tare timed out"));
    }
}

void SupervisorTask::enterDeepSleep() {
    const gpio_num_t imuGpio = static_cast<gpio_num_t>(IMU_INT_PIN);
    rtc_gpio_pullup_en(imuGpio);
    rtc_gpio_pulldown_dis(imuGpio);
    if (digitalRead(IMU_INT_PIN) == LOW) {
        Logger.log(F("[SUP] WARNING: IMU_INT is LOW before sleep; immediate wake expected"));
    }

    const gpio_num_t btnGpio = static_cast<gpio_num_t>(BTN_PIN);
    rtc_gpio_pullup_en(btnGpio);
    rtc_gpio_pulldown_dis(btnGpio);
    if (digitalRead(BTN_PIN) == LOW) {
        Logger.log(F("[SUP] WARNING: BTN_PIN is LOW before sleep; immediate wake expected"));
    }

    const uint64_t wakeMask = (1ULL << IMU_INT_PIN) | (1ULL << BTN_PIN);
    // Keep RTC peripheral domain powered so internal pull-ups remain active during sleep
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 2, 0)
    esp_sleep_enable_ext1_wakeup_io(wakeMask, ESP_EXT1_WAKEUP_ANY_LOW);
#else
    esp_sleep_enable_ext1_wakeup(wakeMask, ESP_EXT1_WAKEUP_ANY_LOW);
#endif

    Logger.flush();
    vTaskDelay(pdMS_TO_TICKS(50));
    esp_deep_sleep_start();
}
