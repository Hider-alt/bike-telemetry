#include "ButtonImpl.h"
#include <Arduino.h>

ButtonImpl::ButtonImpl(int pin, unsigned long debounceMs, bool activeLow)
    : pin(pin),
      debounceMs(debounceMs),
      activeLow(activeLow),
      lastRawState(false),
      stableState(false),
      pressedEdge(false),
      lastChangeTime(0) {
    pinMode(pin, activeLow ? INPUT_PULLUP : INPUT);
}

void ButtonImpl::sync() {
    const bool raw = isRawPressed();
    const unsigned long now = millis();

    if (raw != lastRawState) {
        lastChangeTime = now;
        lastRawState = raw;
    }

    if ((now - lastChangeTime) >= debounceMs && raw != stableState) {
        stableState = raw;
        if (stableState) {
            pressedEdge = true;
        }
    }
}

bool ButtonImpl::isPressed() const {
    return stableState;
}

bool ButtonImpl::isRawPressed() const {
    const int level = digitalRead(pin);
    return activeLow ? (level == LOW) : (level == HIGH);
}

bool ButtonImpl::consumePress() {
    const bool wasPressed = pressedEdge;
    pressedEdge = false;
    return wasPressed;
}
