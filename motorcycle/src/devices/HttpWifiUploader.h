#ifndef __HTTP_WIFI_UPLOADER__
#define __HTTP_WIFI_UPLOADER__

#include "WirelessUploader.h"

class HttpWifiUploader : public WirelessUploader {
public:
    HttpWifiUploader();

    bool connectKnownNetwork(unsigned long totalTimeoutMs,
                             AbortCheckFn shouldAbort,
                             void* abortCtx) override;

    int uploadCsvFile(SdStorage* pSd,
                      const char* filename,
                      const char* endpointUrl,
                      AbortCheckFn shouldAbort,
                      void* abortCtx) override;

    void shutdown() override;
};

#endif
