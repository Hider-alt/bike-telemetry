#ifndef __WIRELESS_TASK__
#define __WIRELESS_TASK__

#include "devices/ApFileServer.h"
#include "devices/SdStorage.h"
#include "devices/WirelessUploader.h"
#include "kernel/Task.h"
#include "model/Context.h"
#include "model/HWPlatform.h"

class WirelessTask : public Task {
public:
    WirelessTask(HWPlatform* pHWPlatform, Context* pContext);

    enum State {
        OFF,
        CONNECTING,
        UPLOADING,
        AP_SERVING
    };

protected:
    void run() override;

private:
    void setState(State s);
    void handleOff();
    void handleConnecting();
    void handleUploading();
    void handleApServing();
    void finishSyncCycle();
    void finishApCycle();
    bool isAbortRequested() const;
    static bool abortCheckCallback(void* ctx);

    State state;
    SdStorage* pSd;
    WirelessUploader* pUploader;
    Context* pContext;
    ApFileServer apServer;
    uint8_t reconnectAttempts;
    unsigned long uploadSkipCount;
    unsigned long uploadProcessedCount;
};

#endif
