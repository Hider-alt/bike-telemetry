#ifndef __BUTTON_IMPL__
#define __BUTTON_IMPL__

#include "Button.h"

class ButtonImpl : public Button {
public:
    ButtonImpl(int pin, unsigned long debounceMs, bool activeLow = true);
    void sync() override;
    bool isPressed() const override;
    bool isRawPressed() const override;
    bool consumePress() override;

private:
    int pin;
    unsigned long debounceMs;
    bool activeLow;
    bool lastRawState;
    bool stableState;
    bool pressedEdge;
    unsigned long lastChangeTime;
};

#endif
