#pragma once

namespace sd {

enum class GuardResult {
    Ok = 0,
    CppException, // the body caught a C++ exception and returned false
    SehException, // access violation or other structured exception
};

// Body of a guarded call. Catch C++ exceptions inside and return false; the shell below
// cannot unwind C++ objects.
using GuardedBody = bool (*)(void* ctx);

// Runs `body(ctx)` inside __try/__except. `seh_code` receives the exception code on
// GuardResult::SehException. Never throws.
GuardResult guarded_call(GuardedBody body, void* ctx, unsigned long* seh_code) noexcept;

} // namespace sd
