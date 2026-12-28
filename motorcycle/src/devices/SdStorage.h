#ifndef __SD_STORAGE__
#define __SD_STORAGE__

#include <Arduino.h>

struct StoredFileInfo {
    char path[96];
    size_t sizeBytes;
};

class SdStorage {
public:
    virtual ~SdStorage() = default;
    virtual bool mount() = 0;
    virtual void unmount() = 0;
    virtual bool isMounted() const = 0;

    /* Session log writing */
    virtual bool openNextLogFile(const char* csvHeader, char* outPath, size_t outPathSize) = 0;
    virtual bool openWritePath(const char* path, bool append) = 0;
    virtual bool reopenCurrentLogFile() = 0;
    virtual bool isLogOpen() const = 0;
    virtual bool writeRaw(const uint8_t* data, size_t len) = 0;
    virtual bool syncLog() = 0;
    virtual void closeLog() = 0;

    /* Post-session scanning, download & management (used only when LoggerTask is CLOSED) */
    virtual bool findNextPendingCsv(char* outFilename, size_t outSize, unsigned long skipCount) = 0;
    virtual bool listDownloadableFiles(StoredFileInfo* outList, size_t maxCount, size_t& outCount) = 0;
    virtual bool deleteFile(const char* path) = 0;
    virtual bool openRead(const char* filename) = 0;
    virtual size_t getReadFileSize() const = 0;
    virtual size_t readChunk(uint8_t* buf, size_t maxLen) = 0;
    virtual int readByte() = 0;
    virtual int availableRead() = 0;
    virtual void closeRead() = 0;
    virtual bool markUploaded(const char* filename) = 0;
};

#endif
