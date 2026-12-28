#include "TestHWTask.h"

TestHWTask::TestHWTask(HWPlatform* pHWPlatform)
    : pHWPlatform(pHWPlatform) {}

void TestHWTask::tick() {
    pHWPlatform->test();
}
