#include "SdFatStorage.h"
#include <Preferences.h>
#include <cstring>
#include <strings.h>
#include "config.h"
#include "kernel/Logger.h"

SdFatStorage::SdFatStorage(int csPin, int mosiPin, int sckPin, int misoPin, uint32_t spiClockMhz)
    : csPin(csPin),
      mosiPin(mosiPin),
      sckPin(sckPin),
      misoPin(misoPin),
      spiClockMhz(spiClockMhz),
      sdSpi(FSPI),
      spiStarted(false),
      mounted(false),
      logIndexLoaded(false),
      lastLogIndex(0),
      currentLogPath{} {}

bool SdFatStorage::mount() {
    if (mounted) {
        return true;
    }

    if (!spiStarted) {
        sdSpi.begin(sckPin, misoPin, mosiPin, csPin);
        spiStarted = true;
    }

    SdSpiConfig config(csPin, DEDICATED_SPI, SD_SCK_MHZ(spiClockMhz), &sdSpi);
    if (!sd.begin(config)) {
        Logger.log(F("[SD] Mount failed (SdFs exFAT/FAT)"));
        mounted = false;
        return false;
    }

    mounted = true;
    Logger.log(String(F("[SD] Mounted at ")) + String(spiClockMhz) + F(" MHz"));
    return true;
}

void SdFatStorage::unmount() {
    closeLog();
    closeRead();
    if (mounted) {
        sd.end();
        mounted = false;
    }
}

bool SdFatStorage::isMounted() const {
    return mounted;
}

bool SdFatStorage::openNextLogFile(const char* csvHeader, char* outPath, size_t outPathSize) {
    if (!mounted) {
        return false;
    }

    closeLog();
    if (!logIndexLoaded) {
        loadLastLogIndex();
    }

    const bool hasUploadedDir = sd.exists(SD_UPLOADED_DIR);
    char candidate[64];
    char uploadedCandidate[80];
    for (uint32_t idx = static_cast<uint32_t>(lastLogIndex) + 1U; idx <= 9999U; ++idx) {
        snprintf(candidate, sizeof(candidate), "%s%04lu%s", SD_LOG_PREFIX, static_cast<unsigned long>(idx), SD_LOG_EXT);
        bool exists = sd.exists(candidate);
        if (!exists && hasUploadedDir) {
            snprintf(
                uploadedCandidate,
                sizeof(uploadedCandidate),
                "%s%s%04lu%s",
                SD_UPLOADED_DIR,
                SD_LOG_PREFIX,
                static_cast<unsigned long>(idx),
                SD_LOG_EXT
            );
            exists = sd.exists(uploadedCandidate);
        }

        if (!exists) {
            if (!logFile.open(candidate, O_WRONLY | O_CREAT | O_EXCL)) {
                Logger.log(String(F("[SD] Failed to create ")) + candidate);
                return false;
            }
            lastLogIndex = static_cast<uint16_t>(idx);
            saveLastLogIndex(lastLogIndex);
            strncpy(currentLogPath, candidate, sizeof(currentLogPath) - 1);
            currentLogPath[sizeof(currentLogPath) - 1] = '\0';

            if (csvHeader != nullptr) {
                const size_t headerLen = strlen(csvHeader);
                if (logFile.write(csvHeader, headerLen) != headerLen || !logFile.sync()) {
                    Logger.log(F("[SD] Failed to write CSV header"));
                    closeLog();
                    return false;
                }
            }

            if (outPath != nullptr && outPathSize > 0) {
                strncpy(outPath, currentLogPath, outPathSize - 1);
                outPath[outPathSize - 1] = '\0';
            }
            Logger.log(String(F("[SD] Opened session file ")) + currentLogPath);
            return true;
        }
    }

    Logger.log(F("[SD] Log index exhausted (max 9999)"));
    return false;
}

bool SdFatStorage::openWritePath(const char* path, bool append) {
    if (!mounted || path == nullptr || path[0] == '\0') {
        return false;
    }

    closeLog();
    const oflag_t flags = O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC);
    if (!logFile.open(path, flags)) {
        Logger.log(String(F("[SD] Failed to open for write: ")) + path);
        return false;
    }
    return true;
}

bool SdFatStorage::reopenCurrentLogFile() {
    if (!mounted) {
        return false;
    }
    if (currentLogPath[0] == '\0') {
        return false;
    }

    closeLog();
    if (!logFile.open(currentLogPath, O_WRONLY | O_CREAT | O_APPEND)) {
        Logger.log(String(F("[SD] Failed to reopen ")) + currentLogPath);
        return false;
    }
    Logger.log(String(F("[SD] Reopened session file ")) + currentLogPath);
    return true;
}

bool SdFatStorage::isLogOpen() const {
    return logFile.isOpen();
}

bool SdFatStorage::writeRaw(const uint8_t* data, size_t len) {
    if (!mounted || !logFile.isOpen() || data == nullptr || len == 0) {
        return false;
    }
    return logFile.write(data, len) == len;
}

bool SdFatStorage::syncLog() {
    if (!mounted || !logFile.isOpen()) {
        return false;
    }
    return logFile.sync();
}

void SdFatStorage::closeLog() {
    if (logFile.isOpen()) {
        logFile.close();
    }
}

bool SdFatStorage::findNextPendingCsv(char* outFilename, size_t outSize, unsigned long skipCount) {
    if (!mounted || outFilename == nullptr || outSize == 0) {
        return false;
    }

    FsFile root;
    if (!root.open("/")) {
        return false;
    }

    FsFile entry;
    char nameBuf[64];
    unsigned long matched = 0;

    while (entry.openNext(&root, O_RDONLY)) {
        const bool isDir = entry.isDir();
        nameBuf[0] = '\0';
        entry.getName(nameBuf, sizeof(nameBuf));
        entry.close();

        if (isDir || nameBuf[0] == '\0' || nameBuf[0] == '.') {
            continue;
        }
        if (!isCsvFilename(nameBuf)) {
            continue;
        }

        if (matched < skipCount) {
            ++matched;
            continue;
        }

        strncpy(outFilename, nameBuf, outSize - 1);
        outFilename[outSize - 1] = '\0';
        root.close();
        return true;
    }

    root.close();
    return false;
}

bool SdFatStorage::listDownloadableFiles(StoredFileInfo* outList, size_t maxCount, size_t& outCount) {
    outCount = 0;
    if (!mounted || outList == nullptr || maxCount == 0) {
        return false;
    }

    collectFilesInDir("/", outList, maxCount, outCount);
    if (outCount < maxCount && sd.exists(SD_UPLOADED_DIR)) {
        collectFilesInDir(SD_UPLOADED_DIR, outList, maxCount, outCount);
    }
    return true;
}

bool SdFatStorage::deleteFile(const char* path) {
    if (!mounted || !isSafeManagedPath(path)) {
        return false;
    }
    if (!sd.exists(path)) {
        return false;
    }

    FsFile target;
    if (!target.open(path, O_RDONLY)) {
        return false;
    }
    const bool isDir = target.isDir();
    target.close();
    if (isDir) {
        return false;
    }

    if (!sd.remove(path)) {
        Logger.log(String(F("[SD] Failed to delete ")) + path);
        return false;
    }
    Logger.log(String(F("[SD] Deleted ")) + path);
    return true;
}

bool SdFatStorage::openRead(const char* filename) {
    if (!mounted || filename == nullptr || filename[0] == '\0') {
        return false;
    }

    closeRead();
    char path[128];
    if (filename[0] == '/') {
        snprintf(path, sizeof(path), "%s", filename);
    } else {
        snprintf(path, sizeof(path), "/%s", filename);
    }

    if (!readFile.open(path, O_RDONLY)) {
        Logger.log(String(F("[SD] Cannot open for read: ")) + path);
        return false;
    }
    return true;
}

size_t SdFatStorage::getReadFileSize() const {
    if (!readFile.isOpen()) {
        return 0;
    }
    return static_cast<size_t>(readFile.fileSize());
}

size_t SdFatStorage::readChunk(uint8_t* buf, size_t maxLen) {
    if (!readFile.isOpen() || buf == nullptr || maxLen == 0) {
        return 0;
    }
    const int n = readFile.read(buf, maxLen);
    return (n > 0) ? static_cast<size_t>(n) : 0;
}

int SdFatStorage::readByte() {
    if (!readFile.isOpen()) {
        return -1;
    }
    return readFile.read();
}

int SdFatStorage::availableRead() {
    if (!readFile.isOpen()) {
        return 0;
    }
    return readFile.available();
}

void SdFatStorage::closeRead() {
    if (readFile.isOpen()) {
        readFile.close();
    }
}

bool SdFatStorage::markUploaded(const char* filename) {
    if (!mounted || filename == nullptr || filename[0] == '\0') {
        return false;
    }

    if (!sd.exists(SD_UPLOADED_DIR)) {
        if (!sd.mkdir(SD_UPLOADED_DIR)) {
            Logger.log(F("[SD] Failed to create /uploaded directory"));
            return false;
        }
    }

    const char* baseName = (filename[0] == '/') ? (filename + 1) : filename;
    char srcPath[96];
    char dstPath[128];
    snprintf(srcPath, sizeof(srcPath), "/%s", baseName);
    snprintf(dstPath, sizeof(dstPath), "%s/%s", SD_UPLOADED_DIR, baseName);

    // Avoid overwriting an earlier archived file with the same name
    if (sd.exists(dstPath)) {
        const char* dot = strrchr(baseName, '.');
        size_t stemLen = (dot != nullptr) ? static_cast<size_t>(dot - baseName) : strlen(baseName);
        if (stemLen > 48) {
            stemLen = 48;
        }
        char stem[52];
        memcpy(stem, baseName, stemLen);
        stem[stemLen] = '\0';
        const char* ext = (dot != nullptr) ? dot : "";

        bool found = false;
        for (int n = 1; n <= 99; ++n) {
            snprintf(dstPath, sizeof(dstPath), "%s/%s_%d%s", SD_UPLOADED_DIR, stem, n, ext);
            if (!sd.exists(dstPath)) {
                found = true;
                break;
            }
        }
        if (!found) {
            Logger.log(String(F("[SD] No free archive name for ")) + baseName);
            return false;
        }
    }

    if (!sd.rename(srcPath, dstPath)) {
        Logger.log(String(F("[SD] Rename failed: ")) + srcPath + F(" -> ") + dstPath);
        return false;
    }

    Logger.log(String(F("[SD] Archived ")) + dstPath);
    return true;
}

void SdFatStorage::loadLastLogIndex() {
    logIndexLoaded = true;
    Preferences prefs;
    if (!prefs.begin(SD_NVS_NAMESPACE, true)) {
        lastLogIndex = 0;
        return;
    }

    if (prefs.isKey(SD_NVS_LOG_INDEX_KEY)) {
        const uint16_t stored = prefs.getUShort(SD_NVS_LOG_INDEX_KEY, 0);
        lastLogIndex = (stored <= 9999U) ? stored : 0;
        Logger.log(String(F("[SD] Loaded last log index from NVS: ")) + String(lastLogIndex));
    } else {
        lastLogIndex = 0;
    }
    prefs.end();
}

void SdFatStorage::saveLastLogIndex(uint16_t index) {
    Preferences prefs;
    if (!prefs.begin(SD_NVS_NAMESPACE, false)) {
        Logger.log(F("[SD] WARNING: Failed to open NVS namespace for log index"));
        return;
    }

    if (prefs.putUShort(SD_NVS_LOG_INDEX_KEY, index) == 0) {
        Logger.log(F("[SD] WARNING: Failed to persist log index in NVS"));
    }
    prefs.end();
}

void SdFatStorage::collectFilesInDir(const char* dirPath,
                                     StoredFileInfo* outList,
                                     size_t maxCount,
                                     size_t& outCount) {
    FsFile dir;
    if (!dir.open(dirPath)) {
        return;
    }

    const bool isRoot = (strcmp(dirPath, "/") == 0);
    FsFile entry;
    char nameBuf[64];

    while (outCount < maxCount && entry.openNext(&dir, O_RDONLY)) {
        const bool isDir = entry.isDir();
        const size_t size = static_cast<size_t>(entry.fileSize());
        nameBuf[0] = '\0';
        entry.getName(nameBuf, sizeof(nameBuf));
        entry.close();

        if (isDir || nameBuf[0] == '\0' || nameBuf[0] == '.') {
            continue;
        }
        if (!isDownloadableFilename(nameBuf)) {
            continue;
        }

        StoredFileInfo& item = outList[outCount++];
        if (isRoot) {
            snprintf(item.path, sizeof(item.path), "/%s", nameBuf);
        } else {
            snprintf(item.path, sizeof(item.path), "%s/%s", dirPath, nameBuf);
        }
        item.sizeBytes = size;
    }

    dir.close();
}

bool SdFatStorage::isCsvFilename(const char* name) {
    const size_t len = strlen(name);
    if (len < 5) {
        return false;
    }
    return strcasecmp(name + len - 4, SD_LOG_EXT) == 0;
}

bool SdFatStorage::isDownloadableFilename(const char* name) {
    const size_t len = strlen(name);
    if (len < 5) {
        return false;
    }
    const char* ext = name + len - 4;
    return (strcasecmp(ext, ".csv") == 0) || (strcasecmp(ext, ".txt") == 0);
}

bool SdFatStorage::isSafeManagedPath(const char* path) {
    if (path == nullptr || path[0] != '/' || path[1] == '\0') {
        return false;
    }
    if (strstr(path, "..") != nullptr || strchr(path, '\\') != nullptr) {
        return false;
    }
    if (!isDownloadableFilename(path)) {
        return false;
    }
    // Restrict deletion to root '/' or '/uploaded/' files
    const char* secondSlash = strchr(path + 1, '/');
    if (secondSlash != nullptr) {
        const size_t prefixLen = static_cast<size_t>(secondSlash - path);
        if (prefixLen != strlen(SD_UPLOADED_DIR) ||
            strncmp(path, SD_UPLOADED_DIR, prefixLen) != 0) {
            return false;
        }
        if (strchr(secondSlash + 1, '/') != nullptr || secondSlash[1] == '\0') {
            return false;
        }
    }
    return true;
}
