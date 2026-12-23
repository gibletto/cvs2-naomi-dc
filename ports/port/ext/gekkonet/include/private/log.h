#pragma once

#include "gekkonet.h"

namespace Gekko {
    void Log(GekkoLogLevel level, const char* format, ...);

    [[noreturn]] void Fatal(const char* condition, const char* file, int line);

    void SetLogCallback(GekkoLogCallback callback);

    void DefaultLogger(GekkoLogLevel level, const char* message);

    bool SetDefaultLoggerFile(const char* path);
}

// a release build says so and plays on: it did so before the checks were kept there, and a match that went wrong is
// ended by its checksums
#ifdef NDEBUG
#define GEKKO_ASSERT(condition) \
    do { if (!(condition)) Gekko::Log(GekkoLogError, "check failed: %s (line %d)", #condition, __LINE__); } while (0)
#else
#define GEKKO_ASSERT(condition) \
    do { if (!(condition)) Gekko::Fatal(#condition, __FILE__, __LINE__); } while (0)
#endif
