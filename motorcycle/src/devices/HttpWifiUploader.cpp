#include "HttpWifiUploader.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "config.h"
#include "kernel/Logger.h"

namespace {
    /**
     * Streaming adapter so HTTPClient posts large CSV files chunk-by-chunk
     * without loading the entire file into RAM.
     */
    class SdFileStream : public Stream {
    public:
        SdFileStream(SdStorage* pSd,
                     WirelessUploader::AbortCheckFn shouldAbort,
                     void* abortCtx)
            : pSd(pSd),
              shouldAbort(shouldAbort),
              abortCtx(abortCtx),
              aborted(false) {}

        int available() override {
            if (checkAbort()) {
                return 0;
            }
            return pSd->availableRead();
        }

        int read() override {
            if (checkAbort()) {
                return -1;
            }
            return pSd->readByte();
        }

        size_t readBytes(uint8_t* buffer, size_t length) override {
            if (checkAbort()) {
                return 0;
            }
            return pSd->readChunk(buffer, length);
        }

        size_t readBytes(char* buffer, size_t length) override {
            return readBytes(reinterpret_cast<uint8_t*>(buffer), length);
        }

        int peek() override {
            return -1;
        }

        size_t write(uint8_t) override {
            return 0;
        }

        bool wasAborted() const {
            return aborted;
        }

    private:
        bool checkAbort() {
            if (!aborted && shouldAbort != nullptr && shouldAbort(abortCtx)) {
                aborted = true;
            }
            return aborted;
        }

        SdStorage* pSd;
        WirelessUploader::AbortCheckFn shouldAbort;
        void* abortCtx;
        bool aborted;
    };
}

HttpWifiUploader::HttpWifiUploader() = default;

bool HttpWifiUploader::connectKnownNetwork(unsigned long totalTimeoutMs,
                                           AbortCheckFn shouldAbort,
                                           void* abortCtx) {
    if (WIFI_NETWORK_COUNT == 0) {
        Logger.log(F("[WIFI] No networks configured"));
        return false;
    }

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(true);
    WiFi.setTxPower(WIFI_TX_POWER);

    const unsigned long startMs = millis();
    const unsigned long sliceMs = totalTimeoutMs / WIFI_NETWORK_COUNT;

    for (size_t i = 0; i < WIFI_NETWORK_COUNT; ++i) {
        if (shouldAbort != nullptr && shouldAbort(abortCtx)) {
            shutdown();
            return false;
        }

        const unsigned long elapsed = millis() - startMs;
        if (elapsed >= totalTimeoutMs) {
            break;
        }

        const char* ssid = WIFI_NETWORKS[i].ssid;
        const char* pass = WIFI_NETWORKS[i].password;
        if (ssid == nullptr || ssid[0] == '\0') {
            continue;
        }

        const unsigned long remaining = totalTimeoutMs - elapsed;
        const unsigned long attemptBudget = (i == WIFI_NETWORK_COUNT - 1) ? remaining : min(sliceMs, remaining);
        const unsigned long attemptStart = millis();

        Logger.log(String(F("[WIFI] Connecting to ")) + ssid);
        WiFi.begin(ssid, pass);

        while (WiFi.status() != WL_CONNECTED) {
            if (shouldAbort != nullptr && shouldAbort(abortCtx)) {
                shutdown();
                return false;
            }
            if ((millis() - attemptStart) >= attemptBudget) {
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(100));
        }

        if (WiFi.status() == WL_CONNECTED) {
            Logger.log(String(F("[WIFI] Connected, IP=")) + WiFi.localIP().toString());
            return true;
        }

        WiFi.disconnect(false);
    }

    Logger.log(F("[WIFI] Connection timed out"));
    shutdown();
    return false;
}

int HttpWifiUploader::uploadCsvFile(SdStorage* pSd,
                                    const char* filename,
                                    const char* endpointUrl,
                                    AbortCheckFn shouldAbort,
                                    void* abortCtx) {
    if (pSd == nullptr || filename == nullptr || endpointUrl == nullptr) {
        return -1;
    }

    if (!pSd->openRead(filename)) {
        return -2;
    }

    const size_t fileSize = pSd->getReadFileSize();
    if (fileSize == 0) {
        pSd->closeRead();
        Logger.log(String(F("[WIFI] Skipping empty file: ")) + filename);
        return -3;
    }

    HTTPClient http;
    http.setConnectTimeout(HTTP_CONNECT_TIMEOUT_MS);
    http.setTimeout(HTTP_REQUEST_TIMEOUT_MS);

    if (!http.begin(endpointUrl)) {
        pSd->closeRead();
        Logger.log(F("[WIFI] HTTPClient begin failed"));
        return -4;
    }

    http.addHeader(F("Content-Type"), F("text/csv"));
    http.addHeader(F("X-Filename"), filename);

    SdFileStream fileStream(pSd, shouldAbort, abortCtx);
    Logger.log(String(F("[WIFI] Uploading ")) + filename + F(" (") + String(fileSize) + F(" bytes)"));

    const int httpCode = http.sendRequest("POST", &fileStream, fileSize);
    http.end();
    pSd->closeRead();

    if (fileStream.wasAborted()) {
        Logger.log(F("[WIFI] Upload aborted"));
        return -5;
    }

    Logger.log(String(F("[WIFI] HTTP status=")) + String(httpCode));
    return httpCode;
}

void HttpWifiUploader::shutdown() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
}
