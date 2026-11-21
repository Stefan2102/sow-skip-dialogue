#include "guard.h"

#include <windows.h>

namespace sd {

namespace {

int capture_code(unsigned long code, unsigned long* out) noexcept {
    if (out != nullptr) {
        *out = code;
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

} // namespace

// No C++ objects with destructors in this frame: required for __try.
GuardResult guarded_call(GuardedBody body, void* ctx, unsigned long* seh_code) noexcept {
    __try {
        return body(ctx) ? GuardResult::Ok : GuardResult::CppException;
    } __except (capture_code(GetExceptionCode(), seh_code)) {
        return GuardResult::SehException;
    }
}

} // namespace sd
