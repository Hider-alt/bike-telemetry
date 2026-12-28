#ifndef __TWAI_CAN_BUS__
#define __TWAI_CAN_BUS__

#include <driver/twai.h>
#include "CanBus.h"

class TwaiCanBus : public CanBus {
public:
    TwaiCanBus(int txPin, int rxPin, uint32_t bitrateKbps, bool listenOnly);
    bool begin() override;
    bool recover() override;
    CanStatus update(CanData& out) override;
    bool isOnline() const override;

private:
    enum class ObdState {
        OBD_IDLE_WAIT,
        OBD_WAITING_RESPONSE,
        OBD_OFFLINE_BACKOFF
    };

    static twai_timing_config_t buildTimingConfig(uint32_t bitrateKbps);
    static bool isObdResponseFrame(const twai_message_t& msg);
    static bool isNegativeMode01Response(const twai_message_t& msg);

    void resetSchedulerState();
    bool handleBusState(const twai_status_info_t& status, unsigned long nowMs);
    void stepPassiveRx(unsigned long nowMs);
    void stepObdScheduler(const twai_status_info_t& status, unsigned long nowMs);
    void enterOfflineBackoff(unsigned long nowMs, bool fromProbe);
    void onEcuOnline();
    uint8_t selectNextPid();
    bool sendObdRequest(uint8_t pid, unsigned long nowMs);
    bool decodeObd2Response(const twai_message_t& msg, uint8_t& outPid, CanData& out);
    void decodeBikeProprietaryFrame(const twai_message_t& msg, CanData& out);
    void applyEngineState(unsigned long nowMs);
    void updateSimulated(CanData& out);

    int txPin;
    int rxPin;
    uint32_t bitrateKbps;
    bool listenOnly;
    bool driverInstalled;
    bool online;

    CanData cachedData;
    ObdState obdState;
    uint8_t pendingPid;
    uint8_t fastIdx;
    uint8_t slowIdx;
    uint8_t fastCyclesCompleted;
    uint8_t consecutiveMisses;

    bool hasSentRequest;
    bool hasValidRx;
    bool isOfflineProbe;
    bool offlineLogged;
    bool busOffLogged;
    bool recoveryInProgress;

    unsigned long reqSentMs;
    unsigned long lastValidRxMs;
    unsigned long lastProbeMs;
    unsigned long simStartMs;
};

#endif
