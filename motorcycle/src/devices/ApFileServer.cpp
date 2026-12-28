#include "ApFileServer.h"
#include <WiFi.h>
#include <cstring>
#include <strings.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "kernel/Logger.h"

ApFileServer::ApFileServer()
    : server(AP_SERVER_PORT),
      pSd(nullptr),
      timeoutMs(AP_TIMEOUT_MS),
      lastActivityMs(0),
      running(false),
      routesRegistered(false),
      streamBuf{},
      fileList{} {}

bool ApFileServer::start(SdStorage* pSdStorage,
                         const char* ssid,
                         const char* password,
                         unsigned long inactivityTimeoutMs) {
    if (running) {
        return true;
    }

    pSd = pSdStorage;
    timeoutMs = inactivityTimeoutMs;

    if (pSd != nullptr && !pSd->isMounted()) {
        pSd->mount();
    }

    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(ssid, password)) {
        Logger.log(F("[AP] Failed to start SoftAP"));
        WiFi.mode(WIFI_OFF);
        return false;
    }
    WiFi.setTxPower(AP_TX_POWER);

    if (!routesRegistered) {
        server.on("/", HTTP_GET, [this]() { handleRoot(); });
        server.on("/download", HTTP_GET, [this]() { handleDownload(); });
        server.on("/delete", HTTP_GET, [this]() { handleDelete(); });
        server.onNotFound([this]() { handleNotFound(); });
        routesRegistered = true;
    }

    server.begin();
    running = true;
    lastActivityMs = millis();

    Logger.log(
        String(F("[AP] Started SSID=")) + ssid +
        F(" | IP=") + WiFi.softAPIP().toString()
    );
    return true;
}

void ApFileServer::handleClient() {
    if (!running) {
        return;
    }
    server.handleClient();
}

void ApFileServer::stop() {
    if (running) {
        server.stop();
        running = false;
    }
    if (pSd != nullptr) {
        pSd->closeRead();
    }
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    Logger.log(F("[AP] Stopped (WIFI_OFF)"));
}

bool ApFileServer::isRunning() const {
    return running;
}

bool ApFileServer::isTimedOut() const {
    return running && ((millis() - lastActivityMs) >= timeoutMs);
}

unsigned long ApFileServer::getRemainingSeconds() const {
    if (!running) {
        return 0;
    }
    const unsigned long elapsed = millis() - lastActivityMs;
    if (elapsed >= timeoutMs) {
        return 0;
    }
    return (timeoutMs - elapsed + 999UL) / 1000UL;
}

void ApFileServer::touchActivity() {
    lastActivityMs = millis();
}

void ApFileServer::handleRoot() {
    touchActivity();

    const bool sdReady = (pSd != nullptr) && (pSd->isMounted() || pSd->mount());
    size_t fileCount = 0;
    if (sdReady) {
        pSd->listDownloadableFiles(fileList, AP_MAX_LISTED_FILES, fileCount);
    }

    const unsigned long remSec = getRemainingSeconds();
    char timeoutBuf[16];
    snprintf(timeoutBuf, sizeof(timeoutBuf), "%02lu:%02lu", remSec / 60UL, remSec % 60UL);

    String html;
    html.reserve(2048);
    html += F(
        "<!DOCTYPE html><html><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>Bike Telemetry</title>"
        "<style>"
        "body{font-family:system-ui,sans-serif;margin:16px;background:#111;color:#eee}"
        "h1{font-size:1.3rem;margin:0 0 8px}"
        ".meta{font-size:.9rem;color:#aaa;margin-bottom:14px}"
        "table{width:100%;border-collapse:collapse;font-size:.9rem}"
        "th,td{padding:8px 6px;border-bottom:1px solid #333;text-align:left;word-break:break-all}"
        ".btn{display:inline-block;padding:6px 10px;border-radius:4px;text-decoration:none;color:#fff;font-size:.82rem;margin:2px 2px 2px 0}"
        ".dl{background:#0a7}.del{background:#c33}.ref{background:#468}"
        "</style></head><body>"
        "<h1>Motorcycle Telemetry Files</h1>"
    );
    html += F("<div class='meta'>SD: ");
    html += sdReady ? F("<b>OK</b>") : F("<b>UNAVAILABLE</b>");
    html += F(" &bull; Timeout: <b>");
    html += timeoutBuf;
    html += F("</b> &bull; <a class='btn ref' href='/'>Refresh</a></div>");

    if (!sdReady) {
        html += F("<p>MicroSD card is not mounted.</p>");
    } else if (fileCount == 0) {
        html += F("<p>No .csv or .txt files found.</p>");
    } else {
        html += F("<table><thead><tr><th>File</th><th>Size</th><th>Actions</th></tr></thead><tbody>");
        for (size_t i = 0; i < fileCount; ++i) {
            const String encoded = urlEncode(fileList[i].path);
            const String escaped = htmlEscape(fileList[i].path);
            char sizeBuf[24];
            snprintf(sizeBuf, sizeof(sizeBuf), "%.2f KB", static_cast<float>(fileList[i].sizeBytes) / 1024.0f);

            html += F("<tr><td>");
            html += escaped;
            html += F("</td><td>");
            html += sizeBuf;
            html += F("</td><td><a class='btn dl' href='/download?file=");
            html += encoded;
            html += F("'>Download</a><a class='btn del' href='/delete?file=");
            html += encoded;
            html += F("' onclick=\"return confirm('Delete file?')\">Delete</a></td></tr>");
        }
        html += F("</tbody></table>");
    }
    html += F("</body></html>");

    server.sendHeader(F("Cache-Control"), F("no-store"));
    server.send(200, F("text/html"), html);
}

void ApFileServer::handleDownload() {
    touchActivity();

    const String fileArg = server.arg(F("file"));
    if (pSd == nullptr || !isSafePath(fileArg.c_str())) {
        server.send(400, F("text/plain"), F("Invalid file path"));
        return;
    }

    if (!pSd->isMounted() && !pSd->mount()) {
        server.send(503, F("text/plain"), F("SD card unavailable"));
        return;
    }

    if (!pSd->openRead(fileArg.c_str())) {
        server.send(404, F("text/plain"), F("File not found"));
        return;
    }

    const size_t fileSize = pSd->getReadFileSize();
    const char* baseName = getBaseName(fileArg.c_str());

    String disposition = F("attachment; filename=\"");
    disposition += baseName;
    disposition += '"';

    server.sendHeader(F("Content-Disposition"), disposition);
    server.sendHeader(F("Cache-Control"), F("no-store"));
    server.sendHeader(F("Connection"), F("close"));
    server.setContentLength(fileSize);
    server.send(200, getMimeType(fileArg.c_str()), "");

    // Stream directly from SdFat FsFile to the socket in fixed-size chunks
    NetworkClient& client = server.client();
    size_t remaining = fileSize;
    while (remaining > 0 && client.connected()) {
        const size_t toRead = (remaining < sizeof(streamBuf)) ? remaining : sizeof(streamBuf);
        const size_t got = pSd->readChunk(streamBuf, toRead);
        if (got == 0) {
            break;
        }

        size_t sent = 0;
        const unsigned long writeStartMs = millis();
        while (sent < got && client.connected()) {
            const size_t n = client.write(streamBuf + sent, got - sent);
            if (n > 0) {
                sent += n;
                touchActivity();
            } else {
                if ((millis() - writeStartMs) >= 5000UL) {
                    remaining = 0;
                    break;
                }
                vTaskDelay(pdMS_TO_TICKS(2));
            }
        }

        if (sent < got) {
            break;
        }
        remaining -= got;
    }

    pSd->closeRead();
    touchActivity();
    Logger.log(String(F("[AP] Served ")) + fileArg + F(" (") + String(fileSize) + F(" bytes)"));
}

void ApFileServer::handleDelete() {
    touchActivity();

    const String fileArg = server.arg(F("file"));
    if (pSd == nullptr || !isSafePath(fileArg.c_str())) {
        server.send(400, F("text/plain"), F("Invalid file path"));
        return;
    }

    if (pSd->isMounted() || pSd->mount()) {
        pSd->deleteFile(fileArg.c_str());
    }

    server.sendHeader(F("Location"), F("/"));
    server.sendHeader(F("Cache-Control"), F("no-store"));
    server.send(303, F("text/plain"), F("Redirecting"));
}

void ApFileServer::handleNotFound() {
    touchActivity();
    server.send(404, F("text/plain"), F("Not found"));
}

bool ApFileServer::isSafePath(const char* path) {
    if (path == nullptr || path[0] != '/' || path[1] == '\0') {
        return false;
    }
    if (strstr(path, "..") != nullptr || strchr(path, '\\') != nullptr) {
        return false;
    }
    for (const char* p = path; *p != '\0'; ++p) {
        if (static_cast<unsigned char>(*p) < 0x20 || *p == '"' || *p == '\'' || *p == '?' || *p == '&') {
            return false;
        }
    }

    const size_t len = strlen(path);
    if (len < 5) {
        return false;
    }
    const char* ext = path + len - 4;
    if (strcasecmp(ext, ".csv") != 0 && strcasecmp(ext, ".txt") != 0) {
        return false;
    }

    // Permit files only in '/' or '/uploaded/'
    const char* secondSlash = strchr(path + 1, '/');
    if (secondSlash != nullptr) {
        const size_t dirLen = static_cast<size_t>(secondSlash - path);
        if (dirLen != strlen(SD_UPLOADED_DIR) ||
            strncmp(path, SD_UPLOADED_DIR, dirLen) != 0) {
            return false;
        }
        if (strchr(secondSlash + 1, '/') != nullptr || secondSlash[1] == '\0') {
            return false;
        }
    }
    return true;
}

const char* ApFileServer::getMimeType(const char* path) {
    const size_t len = strlen(path);
    if (len >= 4 && strcasecmp(path + len - 4, ".csv") == 0) {
        return "text/csv";
    }
    return "text/plain";
}

const char* ApFileServer::getBaseName(const char* path) {
    const char* slash = strrchr(path, '/');
    return (slash != nullptr) ? (slash + 1) : path;
}

String ApFileServer::urlEncode(const char* text) {
    static const char HEX_DIGITS[] = "0123456789ABCDEF";
    String encoded;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p != '\0'; ++p) {
        const unsigned char c = *p;
        if ((c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            encoded += static_cast<char>(c);
        } else {
            encoded += '%';
            encoded += HEX_DIGITS[(c >> 4) & 0x0F];
            encoded += HEX_DIGITS[c & 0x0F];
        }
    }
    return encoded;
}

String ApFileServer::htmlEscape(const char* text) {
    String out;
    for (const char* p = text; *p != '\0'; ++p) {
        switch (*p) {
            case '&':  out += F("&amp;"); break;
            case '<':  out += F("&lt;"); break;
            case '>':  out += F("&gt;"); break;
            case '"':  out += F("&quot;"); break;
            case '\'': out += F("&#39;"); break;
            default:   out += *p; break;
        }
    }
    return out;
}
