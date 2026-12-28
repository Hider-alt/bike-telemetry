#include "HWPlatform.h"
#include <Arduino.h>
#include "config.h"
#include "devices/Bno085Imu.h"
#include "devices/ButtonImpl.h"
#include "devices/GnssUart.h"
#include "devices/HttpWifiUploader.h"
#include "devices/SdFatStorage.h"
#include "devices/TwaiCanBus.h"
#include "kernel/Logger.h"

HWPlatform::HWPlatform()
    : pButton(nullptr),
      pImu(nullptr),
      pGnss(nullptr),
      pCanBus(nullptr),
      pSdStorage(nullptr),
      pWirelessUploader(nullptr),
      testInitialized(false) {}

void HWPlatform::init() {
    pinMode(IMU_INT_PIN, INPUT_PULLUP);

    pButton = new ButtonImpl(BTN_PIN, BTN_DEBOUNCE_MS, true);

    pImu = new Bno085Imu(
        I2C_SDA_PIN,
        I2C_SCL_PIN,
        IMU_INT_PIN,
        BNO08X_I2C_ADDR_PRIMARY,
        BNO08X_I2C_ADDR_FALLBACK,
        I2C_CLOCK_HZ,
        BNO08X_REPORT_INTERVAL_US
    );
    pGnss = new GnssUart(1, GPS_RX_PIN, GPS_TX_PIN, GPS_BAUD_RATE, GPS_RX_BUFFER_SIZE);
    pCanBus = new TwaiCanBus(CAN_TX_PIN, CAN_RX_PIN, CAN_BITRATE_KBPS, CAN_LISTEN_ONLY);
    pSdStorage = new SdFatStorage(SD_CS_PIN, SD_MOSI_PIN, SD_SCK_PIN, SD_MISO_PIN, SD_SPI_CLOCK_MHZ);
    pWirelessUploader = new HttpWifiUploader();
}

void HWPlatform::test() {
    if (!testInitialized) {
        testInitialized = true;
        Logger.log(String(F("[HW TEST] IMU init=")) + (pImu->begin() ? "OK" : "FAIL"));
        Logger.log(String(F("[HW TEST] GNSS init=")) + (pGnss->begin() ? "OK" : "FAIL"));
        Logger.log(String(F("[HW TEST] CAN init=")) + (pCanBus->begin() ? "OK" : "FAIL"));
        Logger.log(String(F("[HW TEST] SD mount=")) + (pSdStorage->mount() ? "OK" : "FAIL"));
    }

    ImuData imu = {};
    GnssData gnss = {};
    CanData can = {};
    pImu->update(imu);
    pGnss->update(gnss);
    pCanBus->update(can);
    pButton->sync();

    Logger.log(
        String(F("[HW TEST] R/P/Y=")) + String(imu.roll_deg, 1) + "/" +
        String(imu.pitch_deg, 1) + "/" + String(imu.yaw_deg, 1) +
        " | GPS_fix=" + String(gnss.gps_valid ? 1 : 0) +
        " sats=" + String(gnss.sats) +
        " | RPM=" + String(can.rpm) +
        " | BTN=" + String(pButton->isRawPressed() ? 1 : 0)
    );
}

Button* HWPlatform::getButton() const {
    return pButton;
}

ImuSensor* HWPlatform::getImu() const {
    return pImu;
}

GnssSensor* HWPlatform::getGnss() const {
    return pGnss;
}

CanBus* HWPlatform::getCanBus() const {
    return pCanBus;
}

SdStorage* HWPlatform::getSdStorage() const {
    return pSdStorage;
}

WirelessUploader* HWPlatform::getWirelessUploader() const {
    return pWirelessUploader;
}
