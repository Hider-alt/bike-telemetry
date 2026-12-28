#ifndef __WIRELESS_UPLOADER__
#define __WIRELESS_UPLOADER__

#include <Arduino.h>
#include "devices/SdStorage.h"

class WirelessUploader {
public:
    virtual ~WirelessUploader() = default;

    using AbortCheckFn = bool (*) (void* ctx);

    virtual bool connectKnownNetwork(unsigned long totalTimeoutMs,
                                     AbortCheckFn shouldAbort,
                                     void* abortCtx) = 0;
    virtual int uploadCsvFile(SdStorage* pSd,
                              const char* filename,
                              const char* endpointUrl,
                              AbortCheckFn shouldAbort,
                              void* abortCtx) = 0;
    virtual void shutdown() = 0;
};

#endif
