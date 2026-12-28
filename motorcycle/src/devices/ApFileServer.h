#ifndef __AP_FILE_SERVER__
#define __AP_FILE_SERVER__

#include <WebServer.h>
#include "config.h"
#include "devices/SdStorage.h"

/**
 * Lightweight on-demand Wi-Fi Access Point and HTTP file browser/downloader.
 * Streams files directly from SdStorage in fixed RAM chunks with zero fs::File dependency.
 */
class ApFileServer {
public:
    ApFileServer();

    bool start(SdStorage* pSd,
               const char* ssid,
               const char* password,
               unsigned long timeoutMs);
    void handleClient();
    void stop();

    bool isRunning() const;
    bool isTimedOut() const;
    unsigned long getRemainingSeconds() const;

private:
    void touchActivity();
    void handleRoot();
    void handleDownload();
    void handleDelete();
    void handleNotFound();

    static bool isSafePath(const char* path);
    static const char* getMimeType(const char* path);
    static const char* getBaseName(const char* path);
    static String urlEncode(const char* text);
    static String htmlEscape(const char* text);

    WebServer server;
    SdStorage* pSd;
    unsigned long timeoutMs;
    unsigned long lastActivityMs;
    bool running;
    bool routesRegistered;

    uint8_t streamBuf[AP_STREAM_CHUNK_SIZE];
    StoredFileInfo fileList[AP_MAX_LISTED_FILES];
};

#endif
