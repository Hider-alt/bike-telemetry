#ifndef __BUTTON__
#define __BUTTON__

class Button {
public:
    virtual ~Button() = default;
    virtual void sync() = 0;
    virtual bool isPressed() const = 0;
    virtual bool isRawPressed() const = 0;
    virtual bool consumePress() = 0;
};

#endif
