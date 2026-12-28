#ifndef __HW_PLATFORM__
#define __HW_PLATFORM__

#include "devices/Button.h"
#include "devices/CanBus.h"
#include "devices/GnssSensor.h"
#include "devices/ImuSensor.h"
#include "devices/SdStorage.h"
#include "devices/WirelessUploader.h"

/**
 * Owns device driver instances created during setup().
 * Each peripheral pointer is handed to exactly one owning task at a time:
 * - SupervisorTask: Button
 * - SensorTask: ImuSensor, GnssSensor, CanBus
 * - LoggerTask: SdStorage while logging/closing/recovering
 * - WirelessTask: WirelessUploader, and SdStorage only while LoggerTask is CLOSED
 */
class HWPlatform {
public:
    HWPlatform();
    void init();
    void test();

    Button* getButton() const;
    ImuSensor* getImu() const;
    GnssSensor* getGnss() const;
    CanBus* getCanBus() const;
    SdStorage* getSdStorage() const;
    WirelessUploader* getWirelessUploader() const;

private:
    Button* pButton;
    ImuSensor* pImu;
    GnssSensor* pGnss;
    CanBus* pCanBus;
    SdStorage* pSdStorage;
    WirelessUploader* pWirelessUploader;
    bool testInitialized;
};

#endif
