#pragma once

#include <Windows.h>
#include <utility>

namespace StatsMouse {

inline bool UnacquireCurrent(void*** global, HRESULT& result) {
    auto* device = global ? *global : nullptr;
    if (!device) return false;
    auto** slots = *reinterpret_cast<void***>(device);
    if (!slots || !slots[8]) return false;
    using Unacquire = HRESULT (STDMETHODCALLTYPE*)(void*);
    result = reinterpret_cast<Unacquire>(slots[8])(device);
    return true;
}

class MouseHandoff {
    bool restore = false, returned = false;
public:
    void Begin(bool enabled) { restore = enabled; returned = false; }
    bool WillRestore() const { return restore; }

    bool TakeReturnedMouse(bool enabled) {
        if (!enabled || returned) return false;
        returned = restore = true;
        return true;
    }

    bool End() { return std::exchange(restore, false); }
};

} // namespace StatsMouse
