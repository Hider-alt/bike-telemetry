#ifndef __CAN_DISCOVERY_TASK__
#define __CAN_DISCOVERY_TASK__

#include <driver/twai.h>
#include "config.h"
#include "devices/ApFileServer.h"
#include "devices/Button.h"
#include "devices/SdStorage.h"
#include "kernel/Task.h"
#include "model/HWPlatform.h"

/**
 * Isolated Euro 5+ CAN bus discovery tool (compiled under __CAN_DISCOVERY__):
 * Phase 1: 15 s passive broadcast sniffer (500 kbps -> 250 kbps auto-fallback)
 * Phase 2: Active Mode 0x01 OBD-II PID scanner (11-bit 0x7DF -> 29-bit 0x18DB33F1)
 * Phase 3: Continuous listen-only monitor with single-click AP file server
 */
class CanDiscoveryTask : public Task {
public:
    explicit CanDiscoveryTask(HWPlatform* pHWPlatform);

protected:
    void run() override;

private:
    struct IdEntry {
        uint32_t id;
        bool extd;
        uint8_t dlc;
        uint32_t count;
        uint8_t firstPayload[8];
        uint8_t lastPayload[8];
        uint8_t changedMask;
        unsigned long lastPrintMs;
    };

    bool startTwai(uint32_t bitrateKbps, bool listenOnly);
    void stopTwai();
    static twai_timing_config_t buildTimingConfig(uint32_t bitrateKbps);

    void runPassiveSniffPhase();
    void runActiveObdScanPhase();
    void runMonitorAndApPhase();

    int findOrAddId(const twai_message_t& msg, bool& isNew, bool& payloadChanged);
    void writeBuffered(const char* text, size_t len);
    void flushRawBuf();
    void writeReportLine(const char* line);
    void formatPayloadHex(const uint8_t* data, uint8_t dlc, char* out, size_t outSize) const;
    void formatChangedMask(uint8_t mask, uint8_t dlc, char* out, size_t outSize) const;

    bool queryObdPid(uint8_t pid,
                     bool useExtended,
                     twai_message_t& responseOut,
                     unsigned long timeoutMs);
    void scanSupportPids(bool useExtended, bool supportedOut[256], bool& anyResponse);
    void formatDecodedPid(uint8_t pid, const twai_message_t& resp, char* out, size_t outSize) const;
    void pollApToggleButton();

    SdStorage* pSd;
    Button* pButton;
    ApFileServer apServer;

    bool sdReady;
    bool twaiInstalled;
    uint32_t activeBitrateKbps;
    uint32_t detectedBitrateKbps;
    unsigned long sniffElapsedMs;
    uint32_t totalPassiveFrames;
    uint32_t rawFramesWritten;

    IdEntry idTable[CAN_DISC_MAX_IDS];
    size_t idCount;

    char rawBuf[2048];
    size_t rawBufIdx;

    bool btnWasPressed;
    unsigned long btnPressStartMs;
};

#endif
