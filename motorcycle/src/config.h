#ifndef __CONFIG__
#define __CONFIG__

#include <Arduino.h>
#include <WiFi.h>

#define SERIAL_BAUD_RATE                115200

/* Bench Testing Flags */
// Uncomment to simulate motorcycle CAN engine data when no bike is connected
// #define DEBUG_SIMULATE_ENGINE
#define DEBUG_SIM_RUN_DURATION_MS       30000UL  // 0 = run forever

/* GPIO Pin Mapping (ESP32-S3 N16R8 - NEVER use GPIOs 33-37, reserved for Octal PSRAM) */
#define I2C_SDA_PIN                     8
#define I2C_SCL_PIN                     9
#define IMU_INT_PIN                     4        // RTC GPIO (also usable as deep-sleep wake source)

#define CAN_TX_PIN                      6
#define CAN_RX_PIN                      7

#define SD_CS_PIN                       10
#define SD_MOSI_PIN                     11
#define SD_SCK_PIN                      12
#define SD_MISO_PIN                     13

#define GPS_RX_PIN                      17       // ESP32 RX <- GNSS module TX
#define GPS_TX_PIN                      18       // ESP32 TX -> GNSS module RX

#define BTN_PIN                         14       // INPUT_PULLUP, active LOW, RTC GPIO

/* BNO085 IMU Configuration */
#define I2C_CLOCK_HZ                    400000UL
#define BNO08X_I2C_ADDR_PRIMARY         0x4B
#define BNO08X_I2C_ADDR_FALLBACK        0x4A
#define BNO08X_REPORT_INTERVAL_US       100000UL // 10 Hz
#define BNO08X_MAX_EVENTS_PER_TICK      16

/* Motion Detection Thresholds (BNO085) */
#define MOTION_ACCEL_THRESHOLD_MS2      0.60f    // Linear acceleration magnitude threshold (m/s^2)
#define MOTION_ANGLE_DELTA_DEG          0.80f    // Orientation change per 20 ms tick (deg)
#define MOTION_HOLD_MS                  1000UL   // Keep BIT_BIKE_MOVING latched briefly after motion

/* GNSS UART Configuration (ATGM336H) */
#define GPS_BAUD_RATE                   115200   // 115200 bps required for reliable 10 Hz NMEA
#define GPS_ENABLE_ATGM336H_10HZ        1        // Auto-configure ATGM336H via $PCAS commands at boot
#define GPS_RX_BUFFER_SIZE              1024
#define GPS_MAX_BYTES_PER_TICK          512

/* CAN Bus (TWAI) Configuration */
#define CAN_BITRATE_KBPS                500
#define CAN_LISTEN_ONLY                 false    // TWAI_MODE_NORMAL required for active OBD-II 0x7DF requests and ACK
#define CAN_RX_QUEUE_LEN                32
#define CAN_TX_QUEUE_LEN                4
#define CAN_MAX_FRAMES_PER_TICK         32

/* Active OBD-II Standard 11-bit Polling Configuration */
#define CAN_OBD_TX_ID                   0x7DF
#define CAN_OBD_RX_MIN_ID               0x7E8
#define CAN_OBD_RX_MAX_ID               0x7EF
#define CAN_TPS_PID                     0x11     // Absolute TPS %; alternative: 0x45 (Relative TPS %)
#define CAN_POLL_MIN_INTERVAL_MS        40UL     // Max 25 req/s (~1% bus load)
#define CAN_OBD_RESPONSE_TIMEOUT_MS     80UL     // Timeout for 0x7E8..0x7EF reply
#define CAN_OFFLINE_MAX_MISSES          3U       // Consecutive timeouts before entering offline backoff
#define CAN_OFFLINE_PROBE_INTERVAL_MS   1500UL   // Single 0x0C probe period while ECU/ignition is off
#define CAN_SLOW_PID_EVERY_N_FAST_CYCLES 4U      // 1 slow PID every 4 full fast cycles
#define CAN_ENGINE_ON_RPM_THRESHOLD     300.0f   // RPM threshold for BIT_ENGINE_ON
#define CAN_ENGINE_OFF_TIMEOUT_MS       2500UL   // Zero rpm/speed/load and clear engine_on if no valid reply

/* MicroSD (SdFat exFAT) Configuration */
#define SD_SPI_CLOCK_MHZ                16
#define SD_BUFFER_SIZE                  4096
#define SD_LINE_BUFFER_SIZE             384
#define SD_SYNC_INTERVAL_MS             5000UL   // Periodic flush/sync to limit write amplification
#define SD_RECOVERY_BACKOFF_MS          4000UL   // Remount retry interval in SD_ERROR
#define SD_LOG_PREFIX                   "/log_"
#define SD_LOG_EXT                      ".csv"
#define SD_UPLOADED_DIR                 "/uploaded"
#define SD_NVS_NAMESPACE                "telemetry"
#define SD_NVS_LOG_INDEX_KEY            "last_log_idx"
#define SD_CLOSE_TIMEOUT_MS             15000UL

/* Wi-Fi Configuration */
struct WifiCredential {
    const char* ssid;
    const char* password;
};

static const WifiCredential WIFI_NETWORKS[] = {
    { "xxx", "xxx" }
};
static const size_t WIFI_NETWORK_COUNT = sizeof(WIFI_NETWORKS) / sizeof(WIFI_NETWORKS[0]);

#define WIFI_TX_POWER                   WIFI_POWER_15dBm
#define WIFI_CONNECT_TIMEOUT_MS         8000UL
#define WIFI_MAX_RECONNECT_ATTEMPTS     3U
#define UPLOAD_ENDPOINT_URL             "http://192.168.1.250:8080/api/telemetry/upload"
#define HTTP_CONNECT_TIMEOUT_MS         5000
#define HTTP_REQUEST_TIMEOUT_MS         15000
#define UPLOAD_MAX_FILES_PER_SESSION    20

/* On-Demand Wi-Fi Access Point & File Server Configuration */
#define AP_SSID                         "Bike-Telemetry"
#define AP_PASSWORD                     "bike1234"  // Minimum 8 characters for WPA2
#define AP_TX_POWER                     WIFI_POWER_15dBm
#define AP_TIMEOUT_MS                   180000UL      // 3 minutes inactivity timeout
#define AP_SERVER_PORT                  80
#define AP_STREAM_CHUNK_SIZE            2048
#define AP_MAX_LISTED_FILES             64

/* CAN Discovery Mode Configuration (__CAN_DISCOVERY__) */
#define CAN_DISC_PASSIVE_DURATION_MS    15000UL
#define CAN_DISC_AUTOBAUD_TIMEOUT_MS    5000UL
#define CAN_DISC_MAX_IDS                64
#define CAN_DISC_MAX_RAW_FRAMES         5000UL
#define CAN_DISC_PID_TIMEOUT_MS         300UL
#define CAN_DISC_RAW_CSV_PATH           "/can_raw_dump.csv"
#define CAN_DISC_REPORT_PATH            "/can_discovery_report.txt"
#define CAN_DISC_MONITOR_PRINT_MS       250UL

/* Supervisor Timings */
#define SUPERVISOR_ARMED_TIMEOUT_MS     20000UL  // 20 s without engine/motion -> back to deep sleep
#define SUPERVISOR_IDLE_TIMEOUT_MS      20000UL  // 20 s idle -> stop logging
#define SUPERVISOR_BTN_SHORT_MIN_MS     100UL    // 100 ms min click
#define SUPERVISOR_BTN_SHORT_MAX_MS     1500UL   // 1.5 s max click -> toggle AP
#define SUPERVISOR_TARE_HOLD_MS         3000UL   // 3 s button hold -> tare IMU
#define SUPERVISOR_HW_INIT_TIMEOUT_MS   2500UL
#define SUPERVISOR_TARE_TIMEOUT_MS      5000UL
#define SUPERVISOR_SYNC_TIMEOUT_MS      120000UL // Safety upper bound for Wi-Fi sync session
#define SUPERVISOR_SLEEP_PREP_TIMEOUT_MS 2000UL  // Max wait for SensorTask to arm BNO085 wake-on-motion
#define BTN_DEBOUNCE_MS                 100UL

/* Sensor Recovery Backoff */
#define SENSOR_RECOVERY_BACKOFF_MS      500UL
#define SENSOR_RECOVERY_MAX_ATTEMPTS    3U
#define SENSOR_DEGRADED_RETRY_MS        5000UL

/* Telemetry Queue Configuration */
#define TELEMETRY_QUEUE_LENGTH          100
#define TELEMETRY_LOG_INTERVAL_MS       100UL    // 10 Hz CSV snapshot rate 

/* FreeRTOS Core Assignment & Task Parameters */
#define CORE_SYSTEM                     0        // Supervisor, Logger, Wireless
#define CORE_SENSORS                    1        // 50 Hz sensor acquisition

#define TASK_PRIO_SUPERVISOR            2
#define TASK_PRIO_SENSORS               3
#define TASK_PRIO_LOGGER                2
#define TASK_PRIO_WIRELESS              1

#define TASK_STACK_SUPERVISOR           4096
#define TASK_STACK_SENSORS              6144
#define TASK_STACK_LOGGER               6144
#define TASK_STACK_WIRELESS             8192
#define TASK_STACK_CAN_DISCOVERY        8192

#define TASK_PERIOD_SUPERVISOR_MS       100
#define TASK_PERIOD_SENSOR_MS           20       // 50 Hz
#define TASK_PERIOD_TEST_HW_MS          1000

#endif
