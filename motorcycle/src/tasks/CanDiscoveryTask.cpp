#include "CanDiscoveryTask.h"
#ifdef __CAN_DISCOVERY__

#include <cstdio>
#include <cstring>
#include "kernel/Logger.h"

namespace {
    static constexpr uint8_t OBD_SUPPORT_PIDS[] = { 0x00, 0x20, 0x40, 0x60, 0x80, 0xA0 };
    static constexpr size_t OBD_SUPPORT_PID_COUNT = sizeof(OBD_SUPPORT_PIDS) / sizeof(OBD_SUPPORT_PIDS[0]);
    static constexpr const char* RAW_CSV_HEADER =
        "timestamp_ms,id_hex,ext,dlc,b0,b1,b2,b3,b4,b5,b6,b7\n";
}

CanDiscoveryTask::CanDiscoveryTask(HWPlatform* pHWPlatform)
    : pSd(pHWPlatform->getSdStorage()),
      pButton(pHWPlatform->getButton()),
      sdReady(false),
      twaiInstalled(false),
      activeBitrateKbps(500),
      detectedBitrateKbps(0),
      sniffElapsedMs(0),
      totalPassiveFrames(0),
      rawFramesWritten(0),
      idTable{},
      idCount(0),
      rawBuf{},
      rawBufIdx(0),
      btnWasPressed(false),
      btnPressStartMs(0) {}

void CanDiscoveryTask::run() {
    Logger.log(F("====== CAN DISCOVERY MODE ======"));
    sdReady = pSd->mount();
    if (!sdReady) {
        Logger.log(F("[DISC] WARNING: SD unavailable - results will be printed on Serial only"));
    }

    runPassiveSniffPhase();
    runActiveObdScanPhase();
    runMonitorAndApPhase();
}

bool CanDiscoveryTask::startTwai(uint32_t bitrateKbps, bool listenOnly) {
    stopTwai();

    const twai_mode_t mode = listenOnly ? TWAI_MODE_LISTEN_ONLY : TWAI_MODE_NORMAL;
    twai_general_config_t gConfig = TWAI_GENERAL_CONFIG_DEFAULT(
        static_cast<gpio_num_t>(CAN_TX_PIN),
        static_cast<gpio_num_t>(CAN_RX_PIN),
        mode
    );
    gConfig.rx_queue_len = 64;
    gConfig.tx_queue_len = 8;

    const twai_timing_config_t tConfig = buildTimingConfig(bitrateKbps);
    const twai_filter_config_t fConfig = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    esp_err_t err = twai_driver_install(&gConfig, &tConfig, &fConfig);
    if (err != ESP_OK) {
        Logger.log(String(F("[DISC] twai_driver_install failed: ")) + esp_err_to_name(err));
        return false;
    }
    twaiInstalled = true;

    err = twai_start();
    if (err != ESP_OK) {
        Logger.log(String(F("[DISC] twai_start failed: ")) + esp_err_to_name(err));
        twai_driver_uninstall();
        twaiInstalled = false;
        return false;
    }

    activeBitrateKbps = bitrateKbps;
    Logger.log(
        String(F("[DISC] TWAI started: ")) + String(bitrateKbps) +
        (listenOnly ? F(" kbps (LISTEN_ONLY)") : F(" kbps (NORMAL)"))
    );
    return true;
}

void CanDiscoveryTask::stopTwai() {
    if (!twaiInstalled) {
        return;
    }
    twai_stop();
    twai_driver_uninstall();
    twaiInstalled = false;
}

twai_timing_config_t CanDiscoveryTask::buildTimingConfig(uint32_t bitrateKbps) {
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

void CanDiscoveryTask::runPassiveSniffPhase() {
    Logger.log(F("[DISC] Phase 1: Passive broadcast sniff (15 s, LISTEN_ONLY)"));

    idCount = 0;
    totalPassiveFrames = 0;
    rawFramesWritten = 0;
    rawBufIdx = 0;
    detectedBitrateKbps = 0;

    bool rawFileOpen = false;
    if (sdReady && pSd->openWritePath(CAN_DISC_RAW_CSV_PATH, false)) {
        rawFileOpen = pSd->writeRaw(
            reinterpret_cast<const uint8_t*>(RAW_CSV_HEADER),
            strlen(RAW_CSV_HEADER)
        );
    }

    startTwai(500, true);
    bool tried250 = false;
    unsigned long phaseStartMs = millis();

    while ((millis() - phaseStartMs) < CAN_DISC_PASSIVE_DURATION_MS) {
        // Auto-fallback from 500 kbps to 250 kbps if silent after 5 s
        if (!tried250 && totalPassiveFrames == 0 &&
            (millis() - phaseStartMs) >= CAN_DISC_AUTOBAUD_TIMEOUT_MS) {
            tried250 = true;
            Logger.log(F("[DISC] No frames at 500 kbps after 5 s - trying 250 kbps"));
            startTwai(250, true);
            phaseStartMs = millis();
            continue;
        }

        twai_message_t msg = {};
        if (twai_receive(&msg, pdMS_TO_TICKS(10)) != ESP_OK) {
            continue;
        }
        if (msg.rtr) {
            continue;
        }

        if (totalPassiveFrames == 0) {
            detectedBitrateKbps = activeBitrateKbps;
        }
        ++totalPassiveFrames;

        bool isNew = false;
        bool changed = false;
        findOrAddId(msg, isNew, changed);
        (void)isNew;
        (void)changed;

        if (rawFileOpen && rawFramesWritten < CAN_DISC_MAX_RAW_FRAMES) {
            char line[128];
            const uint8_t dlc = (msg.data_length_code <= 8) ? msg.data_length_code : 8;
            const int len = snprintf(
                line,
                sizeof(line),
                "%lu,0x%lX,%u,%u,%02X,%02X,%02X,%02X,%02X,%02X,%02X,%02X\n",
                static_cast<unsigned long>(millis()),
                static_cast<unsigned long>(msg.identifier),
                msg.extd ? 1U : 0U,
                static_cast<unsigned>(dlc),
                dlc > 0 ? msg.data[0] : 0U,
                dlc > 1 ? msg.data[1] : 0U,
                dlc > 2 ? msg.data[2] : 0U,
                dlc > 3 ? msg.data[3] : 0U,
                dlc > 4 ? msg.data[4] : 0U,
                dlc > 5 ? msg.data[5] : 0U,
                dlc > 6 ? msg.data[6] : 0U,
                dlc > 7 ? msg.data[7] : 0U
            );
            if (len > 0 && static_cast<size_t>(len) < sizeof(line)) {
                writeBuffered(line, static_cast<size_t>(len));
                ++rawFramesWritten;
            }
        }
    }

    sniffElapsedMs = millis() - phaseStartMs;
    if (sniffElapsedMs == 0) {
        sniffElapsedMs = 1;
    }

    if (rawFileOpen) {
        flushRawBuf();
        pSd->syncLog();
        pSd->closeLog();
        Logger.log(
            String(F("[DISC] Saved ")) + String(rawFramesWritten) +
            F(" raw frames to ") + CAN_DISC_RAW_CSV_PATH
        );
    }

    // Write Phase 1 summary report to Serial and /can_discovery_report.txt
    const bool reportOpen = sdReady && pSd->openWritePath(CAN_DISC_REPORT_PATH, false);
    char line[196];
    writeReportLine("=== CAN DISCOVERY REPORT ===\n");
    snprintf(
        line, sizeof(line),
        "Phase 1: Passive Sniff (%lu ms)\n",
        static_cast<unsigned long>(sniffElapsedMs)
    );
    writeReportLine(line);

    if (detectedBitrateKbps != 0) {
        snprintf(line, sizeof(line), "Detected bitrate: %lu kbps\n", static_cast<unsigned long>(detectedBitrateKbps));
    } else {
        snprintf(line, sizeof(line), "Detected bitrate: NONE (no broadcast frames seen at 500 or 250 kbps)\n");
    }
    writeReportLine(line);

    snprintf(
        line, sizeof(line),
        "Total frames: %lu | Unique IDs: %u (raw dump rows: %lu)\n\n",
        static_cast<unsigned long>(totalPassiveFrames),
        static_cast<unsigned>(idCount),
        static_cast<unsigned long>(rawFramesWritten)
    );
    writeReportLine(line);

    writeReportLine("ID         | TYPE | DLC | COUNT  | HZ    | FIRST                   | LAST                    | CHANGED\n");
    writeReportLine("-----------+------+-----+--------+-------+-------------------------+-------------------------+--------\n");

    const float elapsedSec = static_cast<float>(sniffElapsedMs) * 0.001f;
    for (size_t i = 0; i < idCount; ++i) {
        const IdEntry& e = idTable[i];
        char firstHex[28];
        char lastHex[28];
        char maskStr[12];
        formatPayloadHex(e.firstPayload, e.dlc, firstHex, sizeof(firstHex));
        formatPayloadHex(e.lastPayload, e.dlc, lastHex, sizeof(lastHex));
        formatChangedMask(e.changedMask, e.dlc, maskStr, sizeof(maskStr));

        snprintf(
            line, sizeof(line),
            "0x%08lX | %-4s | %3u | %6lu | %5.1f | %-23s | %-23s | %s\n",
            static_cast<unsigned long>(e.id),
            e.extd ? "EXT" : "STD",
            static_cast<unsigned>(e.dlc),
            static_cast<unsigned long>(e.count),
            static_cast<float>(e.count) / elapsedSec,
            firstHex,
            lastHex,
            maskStr
        );
        writeReportLine(line);
    }
    writeReportLine("\n");

    if (reportOpen) {
        pSd->syncLog();
        pSd->closeLog();
    }
}

void CanDiscoveryTask::runActiveObdScanPhase() {
    Logger.log(F("[DISC] Phase 2: Active OBD-II PID scan (NORMAL mode)"));

    const uint32_t scanBitrate = (detectedBitrateKbps != 0) ? detectedBitrateKbps : 500;
    startTwai(scanBitrate, false);

    const bool reportOpen = sdReady && pSd->openWritePath(CAN_DISC_REPORT_PATH, true);
    char line[196];
    snprintf(
        line, sizeof(line),
        "=== Phase 2: Active OBD-II Mode 0x01 Scan (%lu kbps) ===\n",
        static_cast<unsigned long>(scanBitrate)
    );
    writeReportLine(line);

    bool supportedPids[256] = {};
    bool useExtended = false;
    bool anySupportResponse = false;

    scanSupportPids(false, supportedPids, anySupportResponse);
    if (!anySupportResponse) {
        Logger.log(F("[DISC] No reply on 0x7DF - retrying with 29-bit 0x18DB33F1"));
        useExtended = true;
        memset(supportedPids, 0, sizeof(supportedPids));
        scanSupportPids(true, supportedPids, anySupportResponse);
    }

    if (!anySupportResponse) {
        writeReportLine("No OBD-II responses on 0x7DF (11-bit) or 0x18DB33F1 (29-bit).\n\n");
    } else {
        snprintf(
            line, sizeof(line),
            "OBD-II addressing: %s\n",
            useExtended ? "29-bit Extended (0x18DB33F1)" : "11-bit Standard (0x7DF)"
        );
        writeReportLine(line);

        uint16_t supportedCount = 0;
        for (int pid = 0x01; pid <= 0xBF; ++pid) {
            if (supportedPids[pid]) {
                ++supportedCount;
            }
        }
        snprintf(line, sizeof(line), "Supported PIDs count: %u\n\n", static_cast<unsigned>(supportedCount));
        writeReportLine(line);

        writeReportLine("PID  | RX ID      | RAW PAYLOAD             | DECODED\n");
        writeReportLine("-----+------------+-------------------------+-----------------------\n");

        for (int pid = 0x01; pid <= 0xBF; ++pid) {
            if (!supportedPids[pid]) {
                continue;
            }
            // Skip page bitmask PIDs already queried during support scan
            if (pid == 0x20 || pid == 0x40 || pid == 0x60 || pid == 0x80 || pid == 0xA0) {
                snprintf(line, sizeof(line), "0x%02X | (bitmask)  | -                       | Support page PID\n", pid);
                writeReportLine(line);
                continue;
            }

            twai_message_t resp = {};
            if (queryObdPid(static_cast<uint8_t>(pid), useExtended, resp, CAN_DISC_PID_TIMEOUT_MS)) {
                char hexBuf[28];
                char decodedBuf[48];
                formatPayloadHex(resp.data, resp.data_length_code, hexBuf, sizeof(hexBuf));
                formatDecodedPid(static_cast<uint8_t>(pid), resp, decodedBuf, sizeof(decodedBuf));
                snprintf(
                    line, sizeof(line),
                    "0x%02X | 0x%08lX | %-23s | %s\n",
                    pid,
                    static_cast<unsigned long>(resp.identifier),
                    hexBuf,
                    decodedBuf
                );
            } else {
                snprintf(line, sizeof(line), "0x%02X | TIMEOUT    | -                       | No reply\n", pid);
            }
            writeReportLine(line);
        }
        writeReportLine("\n");
    }

    if (reportOpen) {
        pSd->syncLog();
        pSd->closeLog();
        Logger.log(String(F("[DISC] Report finalized at ")) + CAN_DISC_REPORT_PATH);
    }

    // Return safely to LISTEN_ONLY for continuous monitoring
    startTwai(scanBitrate, true);
}

void CanDiscoveryTask::runMonitorAndApPhase() {
    Logger.log(F("[DISC] Phase 3: Continuous LISTEN_ONLY monitor active"));
    Logger.log(F("[DISC] Single-click BTN_PIN to toggle Wi-Fi AP file download"));

    for (;;) {
        pollApToggleButton();

        if (apServer.isRunning()) {
            apServer.handleClient();
            if (apServer.isTimedOut()) {
                Logger.log(F("[DISC] AP timeout reached"));
                apServer.stop();
            }
        }

        twai_message_t msg = {};
        while (twai_receive(&msg, 0) == ESP_OK) {
            if (msg.rtr) {
                continue;
            }
            bool isNew = false;
            bool changed = false;
            const int idx = findOrAddId(msg, isNew, changed);
            if (idx < 0) {
                continue;
            }

            IdEntry& e = idTable[idx];
            const unsigned long now = millis();
            if (isNew || (changed && (now - e.lastPrintMs) >= CAN_DISC_MONITOR_PRINT_MS)) {
                e.lastPrintMs = now;
                char hexBuf[28];
                formatPayloadHex(msg.data, e.dlc, hexBuf, sizeof(hexBuf));
                Logger.log(
                    String(isNew ? F("[MON NEW] ") : F("[MON CHG] ")) +
                    F("0x") + String(msg.identifier, HEX) +
                    F(" [") + hexBuf + F("]")
                );
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

int CanDiscoveryTask::findOrAddId(const twai_message_t& msg, bool& isNew, bool& payloadChanged) {
    isNew = false;
    payloadChanged = false;
    const uint8_t dlc = (msg.data_length_code <= 8) ? msg.data_length_code : 8;

    for (size_t i = 0; i < idCount; ++i) {
        IdEntry& e = idTable[i];
        if (e.id == msg.identifier && e.extd == (msg.extd != 0)) {
            ++e.count;
            e.dlc = dlc;
            for (uint8_t b = 0; b < dlc; ++b) {
                if (msg.data[b] != e.lastPayload[b]) {
                    payloadChanged = true;
                }
                if (msg.data[b] != e.firstPayload[b]) {
                    e.changedMask |= static_cast<uint8_t>(1U << b);
                }
                e.lastPayload[b] = msg.data[b];
            }
            return static_cast<int>(i);
        }
    }

    if (idCount >= CAN_DISC_MAX_IDS) {
        return -1;
    }

    IdEntry& e = idTable[idCount];
    e.id = msg.identifier;
    e.extd = (msg.extd != 0);
    e.dlc = dlc;
    e.count = 1;
    e.changedMask = 0;
    e.lastPrintMs = millis();
    memset(e.firstPayload, 0, sizeof(e.firstPayload));
    memset(e.lastPayload, 0, sizeof(e.lastPayload));
    memcpy(e.firstPayload, msg.data, dlc);
    memcpy(e.lastPayload, msg.data, dlc);

    isNew = true;
    return static_cast<int>(idCount++);
}

void CanDiscoveryTask::writeBuffered(const char* text, size_t len) {
    if (len > sizeof(rawBuf)) {
        return;
    }
    if (rawBufIdx + len > sizeof(rawBuf)) {
        flushRawBuf();
    }
    memcpy(rawBuf + rawBufIdx, text, len);
    rawBufIdx += len;
}

void CanDiscoveryTask::flushRawBuf() {
    if (rawBufIdx == 0) {
        return;
    }
    pSd->writeRaw(reinterpret_cast<const uint8_t*>(rawBuf), rawBufIdx);
    rawBufIdx = 0;
}

void CanDiscoveryTask::writeReportLine(const char* line) {
    if (line == nullptr) {
        return;
    }
    const size_t len = strlen(line);
    if (sdReady && pSd->isLogOpen()) {
        pSd->writeRaw(reinterpret_cast<const uint8_t*>(line), len);
    }

    // Strip trailing newline since Logger.log appends one
    if (len > 0 && line[len - 1] == '\n') {
        String s;
        s.reserve(len);
        s.concat(line, len - 1);
        Logger.log(s);
    } else {
        Logger.log(line);
    }
}

void CanDiscoveryTask::formatPayloadHex(const uint8_t* data, uint8_t dlc, char* out, size_t outSize) const {
    if (outSize == 0) {
        return;
    }
    const uint8_t n = (dlc <= 8) ? dlc : 8;
    size_t pos = 0;
    out[0] = '\0';
    for (uint8_t i = 0; i < n && (pos + 4) < outSize; ++i) {
        const int w = snprintf(out + pos, outSize - pos, (i == 0) ? "%02X" : " %02X", data[i]);
        if (w <= 0) {
            break;
        }
        pos += static_cast<size_t>(w);
    }
}

void CanDiscoveryTask::formatChangedMask(uint8_t mask, uint8_t dlc, char* out, size_t outSize) const {
    if (outSize < 9) {
        if (outSize > 0) {
            out[0] = '\0';
        }
        return;
    }
    const uint8_t n = (dlc <= 8) ? dlc : 8;
    for (uint8_t i = 0; i < n; ++i) {
        out[i] = ((mask & (1U << i)) != 0) ? 'X' : '.';
    }
    out[n] = '\0';
}

bool CanDiscoveryTask::queryObdPid(uint8_t pid,
                                   bool useExtended,
                                   twai_message_t& responseOut,
                                   unsigned long timeoutMs) {
    // Discard stale buffered frames before sending the next request
    twai_message_t stale = {};
    while (twai_receive(&stale, 0) == ESP_OK) {}

    twai_message_t req = {};
    req.identifier = useExtended ? 0x18DB33F1UL : 0x7DFUL;
    req.extd = useExtended ? 1 : 0;
    req.rtr = 0;
    req.data_length_code = 8;
    req.data[0] = 0x02;
    req.data[1] = 0x01;
    req.data[2] = pid;

    if (twai_transmit(&req, pdMS_TO_TICKS(50)) != ESP_OK) {
        return false;
    }

    const unsigned long startMs = millis();
    while ((millis() - startMs) < timeoutMs) {
        twai_message_t msg = {};
        if (twai_receive(&msg, pdMS_TO_TICKS(10)) != ESP_OK) {
            continue;
        }
        if (msg.rtr || msg.data_length_code < 4) {
            continue;
        }

        const bool idMatch = useExtended
            ? (msg.extd != 0 && (msg.identifier & 0xFFFFFF00UL) == 0x18DAF100UL)
            : (msg.extd == 0 && msg.identifier >= 0x7E8UL && msg.identifier <= 0x7EFUL);
        if (!idMatch) {
            continue;
        }

        if (msg.data[1] == 0x41 && msg.data[2] == pid) {
            responseOut = msg;
            return true;
        }
    }
    return false;
}

void CanDiscoveryTask::scanSupportPids(bool useExtended, bool supportedOut[256], bool& anyResponse) {
    anyResponse = false;

    for (size_t i = 0; i < OBD_SUPPORT_PID_COUNT; ++i) {
        const uint8_t basePid = OBD_SUPPORT_PIDS[i];
        twai_message_t resp = {};
        if (!queryObdPid(basePid, useExtended, resp, CAN_DISC_PID_TIMEOUT_MS)) {
            continue;
        }
        if (resp.data_length_code < 7) {
            continue;
        }

        anyResponse = true;
        const uint32_t mask =
            (static_cast<uint32_t>(resp.data[3]) << 24) |
            (static_cast<uint32_t>(resp.data[4]) << 16) |
            (static_cast<uint32_t>(resp.data[5]) << 8) |
            static_cast<uint32_t>(resp.data[6]);

        for (uint8_t bit = 0; bit < 32; ++bit) {
            if ((mask & (1UL << (31 - bit))) != 0) {
                const uint16_t pid = static_cast<uint16_t>(basePid) + 1U + bit;
                if (pid < 256) {
                    supportedOut[pid] = true;
                }
            }
        }
    }
}

void CanDiscoveryTask::formatDecodedPid(uint8_t pid,
                                        const twai_message_t& resp,
                                        char* out,
                                        size_t outSize) const {
    const uint8_t a = (resp.data_length_code > 3) ? resp.data[3] : 0;
    const uint8_t b = (resp.data_length_code > 4) ? resp.data[4] : 0;

    switch (pid) {
        case 0x04:
            snprintf(out, outSize, "Load %.1f%%", (static_cast<float>(a) * 100.0f) / 255.0f);
            break;
        case 0x05:
            snprintf(out, outSize, "Coolant %d C", static_cast<int>(a) - 40);
            break;
        case 0x0C:
            snprintf(
                out, outSize, "RPM %.1f",
                static_cast<float>((static_cast<uint16_t>(a) << 8) | b) * 0.25f
            );
            break;
        case 0x0D:
            snprintf(out, outSize, "Speed %u km/h", static_cast<unsigned>(a));
            break;
        case 0x0F:
            snprintf(out, outSize, "IAT %d C", static_cast<int>(a) - 40);
            break;
        case 0x11:
            snprintf(out, outSize, "TPS %.1f%%", (static_cast<float>(a) * 100.0f) / 255.0f);
            break;
        case 0x42:
            snprintf(
                out, outSize, "Battery %.3f V",
                static_cast<float>((static_cast<uint16_t>(a) << 8) | b) * 0.001f
            );
            break;
        default:
            snprintf(out, outSize, "-");
            break;
    }
}

void CanDiscoveryTask::pollApToggleButton() {
    const bool pressed = pButton->isRawPressed();
    const unsigned long now = millis();

    if (pressed && !btnWasPressed) {
        btnWasPressed = true;
        btnPressStartMs = now;
    } else if (!pressed && btnWasPressed) {
        const unsigned long heldMs = now - btnPressStartMs;
        btnWasPressed = false;

        if (heldMs >= SUPERVISOR_BTN_SHORT_MIN_MS &&
            heldMs <= SUPERVISOR_BTN_SHORT_MAX_MS) {
            if (apServer.isRunning()) {
                apServer.stop();
            } else {
                apServer.start(pSd, AP_SSID, AP_PASSWORD, AP_TIMEOUT_MS);
            }
        }
    }
}

#endif // __CAN_DISCOVERY__
