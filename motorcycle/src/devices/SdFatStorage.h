#ifndef __SD_FAT_STORAGE__
#define __SD_FAT_STORAGE__

#include <SPI.h>
#include <SdFat.h>
#include "SdStorage.h"

class SdFatStorage : public SdStorage {
public:
    SdFatStorage(int csPin, int mosiPin, int sckPin, int misoPin, uint32_t spiClockMhz);

    bool mount() override;
    void unmount() override;
    bool isMounted() const override;

    bool openNextLogFile(const char* csvHeader, char* outPath, size_t outPathSize) override;
    bool openWritePath(const char* path, bool append) override;
    bool reopenCurrentLogFile() override;
    bool isLogOpen() const override;
    bool writeRaw(const uint8_t* data, size_t len) override;
    bool syncLog() override;
    void closeLog() override;

    bool findNextPendingCsv(char* outFilename, size_t outSize, unsigned long skipCount) override;
    bool listDownloadableFiles(StoredFileInfo* outList, size_t maxCount, size_t& outCount) override;
    bool deleteFile(const char* path) override;
    bool openRead(const char* filename) override;
    size_t getReadFileSize() const override;
    size_t readChunk(uint8_t* buf, size_t maxLen) override;
    int readByte() override;
    int availableRead() override;
    void closeRead() override;
    bool markUploaded(const char* filename) override;

private:
    void loadLastLogIndex();
    void saveLastLogIndex(uint16_t index);
    void collectFilesInDir(const char* dirPath, StoredFileInfo* outList, size_t maxCount, size_t& outCount);
    static bool isCsvFilename(const char* name);
    static bool isDownloadableFilename(const char* name);
    static bool isSafeManagedPath(const char* path);

    int csPin;
    int mosiPin;
    int sckPin;
    int misoPin;
    uint32_t spiClockMhz;

    SPIClass sdSpi;
    SdFs sd;
    FsFile logFile;
    FsFile readFile;
    bool spiStarted;
    bool mounted;
    bool logIndexLoaded;
    uint16_t lastLogIndex;
    char currentLogPath[64];
};

#endif
