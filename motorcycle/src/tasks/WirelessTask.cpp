#include "WirelessTask.h"
#include <WiFi.h>
#include "config.h"
#include "kernel/Logger.h"

WirelessTask::WirelessTask(HWPlatform* pHWPlatform, Context* pContext)
    : state(OFF),
      pSd(pHWPlatform->getSdStorage()),
      pUploader(pHWPlatform->getWirelessUploader()),
      pContext(pContext),
      reconnectAttempts(0),
      uploadSkipCount(0),
      uploadProcessedCount(0) {
    setState(OFF);
}

void WirelessTask::run() {
    pUploader->shutdown();

    for (;;) {
        switch (state) {
            case OFF:
                handleOff();
                break;

            case CONNECTING:
                handleConnecting();
                break;

            case UPLOADING:
                handleUploading();
                break;

            case AP_SERVING:
                handleApServing();
                break;
        }
    }
}

void WirelessTask::handleOff() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[WIFI] OFF"));
    }

    // Wait until SupervisorTask triggers WiFi Sync or AP
    const EventBits_t cmd = pContext->waitBits(
        SysEvents::CMD_START_WIRELESS | SysEvents::CMD_START_AP,
        true,
        false,
        portMAX_DELAY
    );
    if ((cmd & SysEvents::CMD_START_AP) != 0) {
        pContext->clearBits(SysEvents::CMD_STOP_AP | SysEvents::EVT_AP_DONE);
        setState(AP_SERVING);
    } else if ((cmd & SysEvents::CMD_START_WIRELESS) != 0) {
        pContext->clearBits(SysEvents::CMD_STOP_WIRELESS | SysEvents::EVT_SYNC_DONE);
        reconnectAttempts = 0;
        uploadSkipCount = 0;
        uploadProcessedCount = 0;
        setState(CONNECTING);
    }
}

void WirelessTask::handleConnecting() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[WIFI] CONNECTING"));
    }

    if (pUploader->connectKnownNetwork(WIFI_CONNECT_TIMEOUT_MS, abortCheckCallback, this)) {
        setState(UPLOADING);
    } else {
        finishSyncCycle();
    }
}

void WirelessTask::handleUploading() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[WIFI] UPLOADING"));
    }

    if (!pSd->isMounted() && !pSd->mount()) {
        Logger.log(F("[WIFI] SD unavailable - skipping upload"));
        finishSyncCycle();
        return;
    }

    char filename[64];
    bool connectionLost = false;

    while (uploadProcessedCount < UPLOAD_MAX_FILES_PER_SESSION && !isAbortRequested()) {
        if (WiFi.status() != WL_CONNECTED) {
            Logger.log(F("[WIFI] Link lost during upload"));
            connectionLost = true;
            break;
        }
        if (!pSd->findNextPendingCsv(filename, sizeof(filename), uploadSkipCount)) {
            Logger.log(F("[WIFI] No more pending CSV files"));
            break;
        }

        ++uploadProcessedCount;
        const int status = pUploader->uploadCsvFile(
            pSd,
            filename,
            UPLOAD_ENDPOINT_URL,
            abortCheckCallback,
            this
        );

        if (status == 200) {
            if (!pSd->markUploaded(filename)) {
                ++uploadSkipCount;
            }
        } else if (status == -5) {
            break;
        } else if (WiFi.status() != WL_CONNECTED) {
            Logger.log(F("[WIFI] Link lost during upload"));
            connectionLost = true;
            break;
        } else {
            ++uploadSkipCount;
        }
    }

    pSd->closeRead();
    if (connectionLost && !isAbortRequested() && reconnectAttempts < WIFI_MAX_RECONNECT_ATTEMPTS) {
        ++reconnectAttempts;
        Logger.log(
            String(F("[WIFI] Reconnecting (attempt ")) +
            String(reconnectAttempts) + F("/") +
            String(WIFI_MAX_RECONNECT_ATTEMPTS) + F(")")
        );
        pUploader->shutdown();
        setState(CONNECTING);
    } else {
        finishSyncCycle();
    }
}

void WirelessTask::handleApServing() {
    if (checkAndSetJustEntered()) {
        Logger.log(F("[WIFI] AP_SERVING"));
        if (!apServer.start(pSd, AP_SSID, AP_PASSWORD, AP_TIMEOUT_MS)) {
            finishApCycle();
            return;
        }
    }

    apServer.handleClient();

    if (pContext->consumeBit(SysEvents::CMD_STOP_AP)) {
        Logger.log(F("[WIFI] AP stop requested"));
        finishApCycle();
        return;
    }
    if (apServer.isTimedOut()) {
        Logger.log(F("[WIFI] AP inactivity timeout reached"));
        finishApCycle();
        return;
    }

    vTaskDelay(pdMS_TO_TICKS(10));
}

void WirelessTask::setState(State s) {
    state = s;
    onStateChanged();
}

void WirelessTask::finishSyncCycle() {
    pUploader->shutdown();
    pContext->clearBits(SysEvents::CMD_STOP_WIRELESS);
    pContext->setBits(SysEvents::EVT_SYNC_DONE);
    setState(OFF);
}

void WirelessTask::finishApCycle() {
    apServer.stop();
    pContext->clearBits(SysEvents::CMD_STOP_AP);
    pContext->setBits(SysEvents::EVT_AP_DONE);
    setState(OFF);
}

bool WirelessTask::isAbortRequested() const {
    return (pContext->getBits() & SysEvents::CMD_STOP_WIRELESS) != 0;
}

bool WirelessTask::abortCheckCallback(void* ctx) {
    WirelessTask* self = static_cast<WirelessTask*>(ctx);
    return (self != nullptr) && self->isAbortRequested();
}
