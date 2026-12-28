#include "GnssUart.h"
#include "config.h"
#include "kernel/Logger.h"

GnssUart::GnssUart(uint8_t uartNum, int rxPin, int txPin, uint32_t baudRate, size_t rxBufferSize)
    : rxPin(rxPin),
      txPin(txPin),
      baudRate(baudRate),
      rxBufferSize(rxBufferSize),
      online(false),
      serial(uartNum) {}

bool GnssUart::begin() {
    serial.setRxBufferSize(rxBufferSize);

#if defined(GPS_ENABLE_ATGM336H_10HZ) && GPS_ENABLE_ATGM336H_10HZ
    // Step 1: If module is at factory default 9600 bps, switch it to 115200 bps.
    // If it is already at 115200 bps (e.g. warm wake), it ignores the 9600 bps frame.
    if (baudRate == 115200UL) {
        serial.begin(9600, SERIAL_8N1, rxPin, txPin);
        delay(100);
        serial.print(F("$PCAS01,5*19\r\n"));
        serial.flush();
        delay(150);
        serial.end();
    }

    serial.begin(baudRate, SERIAL_8N1, rxPin, txPin);
    delay(100);

    // Enable only GGA (lat/lon/alt/sats) and RMC (lat/lon/speed/validity)
    serial.print(F("$PCAS03,1,0,0,0,1,0,0,0*02\r\n"));
    delay(50);

    // Set navigation update interval to 100 ms (10 Hz)
    serial.print(F("$PCAS02,100*1E\r\n"));
    serial.flush();
    delay(50);
#else
    serial.begin(baudRate, SERIAL_8N1, rxPin, txPin);
#endif

    online = true;
    Logger.log(
        String(F("[GNSS] UART initialized at ")) + String(baudRate) + F(" bps")
#if defined(GPS_ENABLE_ATGM336H_10HZ) && GPS_ENABLE_ATGM336H_10HZ
        + F(" (ATGM336H configured for 10 Hz)")
#endif
    );
    return true;
}

void GnssUart::update(GnssData& out) {
    out.gps_new = false;
    if (!online) {
        return;
    }

    int bytesRead = 0;
    while (serial.available() > 0 && bytesRead < GPS_MAX_BYTES_PER_TICK) {
        gps.encode(static_cast<char>(serial.read()));
        ++bytesRead;
    }

    if (gps.location.isUpdated()) {
        out.gps_valid = gps.location.isValid();
        if (out.gps_valid) {
            out.lat = gps.location.lat();
            out.lon = gps.location.lng();
        }
        out.gps_new = true;
    } else if (gps.location.isValid() && gps.location.age() > 2500) {
        out.gps_valid = false;
    }

    if (gps.speed.isUpdated() && gps.speed.isValid()) {
        out.gps_speed_kmh = static_cast<float>(gps.speed.kmph());
    }
    if (gps.altitude.isUpdated() && gps.altitude.isValid()) {
        out.altitude_m = static_cast<float>(gps.altitude.meters());
    }
    if (gps.satellites.isUpdated() && gps.satellites.isValid()) {
        out.sats = static_cast<uint8_t>(gps.satellites.value());
    }
}

bool GnssUart::isOnline() const {
    return online;
}
