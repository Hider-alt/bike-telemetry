#ifndef __TELEMETRY_TYPES__
#define __TELEMETRY_TYPES__

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>

/**
 * Fixed-size snapshot packet pushed to telemetryQueue at 10 Hz (matches IMU & GNSS).
 * Slower/asynchronous signals (e.g. CAN PIDs) use Zero-Order Hold; gps_new flags fresh fixes.
 */
struct TelemetryPacket {
    uint32_t timestamp_ms;

    // IMU orientation (Euler ZYX from Game Rotation Vector quaternion)
    float roll_deg;
    float pitch_deg;
    float yaw_deg;
    float quat_r;
    float quat_i;
    float quat_j;
    float quat_k;

    // IMU linear acceleration (m/s^2, gravity removed)
    float acc_x;
    float acc_y;
    float acc_z;

    // GNSS (Zero-Order Hold between 10 Hz fixes)
    double lat;
    double lon;
    float gps_speed_kmh;
    float altitude_m;
    uint8_t sats;
    bool gps_valid;
    bool gps_new;

    // CAN Bus / Engine telemetry
    uint16_t rpm;
    float can_speed_kmh;
    uint8_t gear;
    float throttle_pct;
    float engine_load_pct;
    float coolant_temp_c;
    float iat_temp_c;
    uint8_t baro_kpa;
    float ecu_voltage_v;
};

struct ImuData {
    float roll_deg;
    float pitch_deg;
    float yaw_deg;
    float quat_r;
    float quat_i;
    float quat_j;
    float quat_k;
    float acc_x;
    float acc_y;
    float acc_z;
    bool has_orientation;
    bool has_accel;
};

struct GnssData {
    double lat;
    double lon;
    float gps_speed_kmh;
    float altitude_m;
    uint8_t sats;
    bool gps_valid;
    bool gps_new;
};

struct CanData {
    uint16_t rpm;
    float can_speed_kmh;
    uint8_t gear;
    float throttle_pct;
    float engine_load_pct;
    float coolant_temp_c;
    float iat_temp_c;
    uint8_t baro_kpa;
    float ecu_voltage_v;
    bool engine_on;
};

/* FreeRTOS EventGroup bit allocation (bits 0..23 are usable on ESP32) */
namespace SysEvents {
    // Sensors (SensorTask)
    static constexpr EventBits_t CMD_START_SAMPLING  = (1UL << 0);
    static constexpr EventBits_t CMD_STOP_SAMPLING   = (1UL << 1);
    static constexpr EventBits_t CMD_TARE_BNO        = (1UL << 2);
    static constexpr EventBits_t BIT_SENSORS_READY   = (1UL << 3);
    static constexpr EventBits_t BIT_ENGINE_ON       = (1UL << 4);
    static constexpr EventBits_t BIT_BIKE_MOVING     = (1UL << 5);
    static constexpr EventBits_t EVT_TARE_DONE       = (1UL << 6);
    static constexpr EventBits_t EVT_TARE_ERR        = (1UL << 7);

    // Logger / SD (LoggerTask)
    static constexpr EventBits_t CMD_START_LOG       = (1UL << 8);
    static constexpr EventBits_t CMD_STOP_LOG        = (1UL << 9);
    static constexpr EventBits_t EVT_SD_CLOSED       = (1UL << 10);
    static constexpr EventBits_t EVT_SD_ERROR        = (1UL << 11);

    // Wireless / AP (WirelessTask)
    static constexpr EventBits_t CMD_START_WIRELESS  = (1UL << 12);
    static constexpr EventBits_t CMD_STOP_WIRELESS   = (1UL << 13);
    static constexpr EventBits_t EVT_SYNC_DONE       = (1UL << 14);
    static constexpr EventBits_t CMD_START_AP        = (1UL << 15);
    static constexpr EventBits_t CMD_STOP_AP         = (1UL << 16);
    static constexpr EventBits_t EVT_AP_DONE         = (1UL << 17);

    // Power / Sleep
    static constexpr EventBits_t CMD_PREPARE_SLEEP   = (1UL << 18);
    static constexpr EventBits_t EVT_IMU_SLEEP_READY = (1UL << 19);
    static constexpr EventBits_t BIT_TELEMETRY_ACTIVE = (1UL << 20);
}

static constexpr const char* TELEMETRY_CSV_HEADER =
    "timestamp_ms,roll_deg,pitch_deg,yaw_deg,"
    "quat_r,quat_i,quat_j,quat_k,"
    "acc_x,acc_y,acc_z,"
    "lat,lon,gps_speed_kmh,altitude_m,sats,gps_valid,gps_new,"
    "rpm,can_speed_kmh,gear,throttle_pct,engine_load_pct,"
    "coolant_temp_c,iat_temp_c,baro_kpa,ecu_voltage_v\n";

#endif
