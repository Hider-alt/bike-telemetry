#ifndef __LOGGER_TASK__
#define __LOGGER_TASK__

#include "config.h"
#include "devices/SdStorage.h"
#include "kernel/Task.h"
#include "model/Context.h"
#include "model/HWPlatform.h"

class LoggerTask : public Task {
public:
    LoggerTask(HWPlatform* pHWPlatform, Context* pContext);

    enum State {
        CLOSED,
        LOGGING,
        CLOSING,
        SD_ERROR
    };

protected:
    void run() override;

private:
    void setState(State s);
    void handleClosed();
    void handleLogging();
    void handleClosing();
    void handleSdError();
    bool appendPacketToBuffer(const TelemetryPacket& pkt);
    bool flushBufferToSd();
    bool openSessionFile();

    State state;
    SdStorage* pSd;
    Context* pContext;

    uint8_t sdBuf[SD_BUFFER_SIZE];
    size_t bufIdx;
    bool dirtySinceSync;
    unsigned long lastSyncMs;
    unsigned long lastRecoveryMs;
};

#endif
