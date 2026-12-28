#ifndef __SUPERVISOR_TASK__
#define __SUPERVISOR_TASK__

#include "devices/Button.h"
#include "kernel/Task.h"
#include "model/Context.h"
#include "model/HWPlatform.h"

class SupervisorTask : public Task {
public:
    SupervisorTask(HWPlatform* pHWPlatform, Context* pContext);
    void tick() override;

    enum State {
        INIT,
        ARMED,
        LOGGING,
        CLOSING_LOG,
        WIFI_SYNC,
        AP_MODE,
        DEEP_SLEEP
    };

private:
    void setState(State s);
    void handleInit();
    void handleArmed();
    void handleLogging();
    void handleClosingLog();
    void handleWifiSync();
    void handleApMode();
    void handleDeepSleep();
    void handleButtonGesture(bool bikeMoving);
    void onShortClick(bool bikeMoving);
    void handleTareEvents();
    void enterDeepSleep();

    State state;
    HWPlatform* pHWPlatform;
    Button* pButton;
    Context* pContext;

    unsigned long lastActiveMs;
    unsigned long btnPressStartMs;
    bool btnWasPressed;
    bool btnLongHandled;
    bool tarePending;
    unsigned long tareStartMs;
    bool pendingApMode;
    bool abortingSync;
    bool syncTimeoutAbortSent;
    bool initReadyLogged;
};

#endif
