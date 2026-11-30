#pragma once

#include <format>
#include <SDL3/SDL_assert.h>
#include <SDL3/SDL_log.h>
#include <string_view>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

class Diag final
{
public:
    enum class Level
    {
        Debug,
        Info,
        Warn,
        Error
    };

    Diag() = delete;
    ~Diag() = default;
    Diag(const Diag&) = delete;
    Diag& operator=(const Diag&) = delete;
    Diag(Diag&&) = delete;
    Diag& operator=(Diag&&) = delete;

    template<Level level, class... Args>
    static void Log(
        const char* file,
        const int line,
        std::format_string<Args...> pattern,
        // make_format_args borrows arguments as lvalues; forwarding is intentionally omitted.
        // NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward)
        Args&&... args)
    {
        static_assert((std::formattable<Args, char> && ...),
            "All arguments must be formattable with std::format");

        LogImpl(level, file, line, pattern.get(), std::make_format_args(args...));
    }

    /// Platform-specific check if a debugger is attached.
    static bool IsDebuggerAttached();

    static void ShowAlert();

    static std::string_view GetRelativePath(const char* path);

private:
    static void InstallLogOutputInterceptor();

    static void LogImpl(
        Level level, const char* file, int line, std::string_view pattern, std::format_args args);
};

#define GG_DEBUG(...) Diag::Log<Diag::Level::Debug>(__FILE__, __LINE__, __VA_ARGS__)
#define GG_INFO(...) Diag::Log<Diag::Level::Info>(__FILE__, __LINE__, __VA_ARGS__)
#define GG_WARN(...) Diag::Log<Diag::Level::Warn>(__FILE__, __LINE__, __VA_ARGS__)
#define GG_ERROR(...) Diag::Log<Diag::Level::Error>(__FILE__, __LINE__, __VA_ARGS__)

#ifdef __EMSCRIPTEN__
#define GG_DEBUG_BREAK void(emscripten_debugger())
#else
#define GG_DEBUG_BREAK void(Diag::IsDebuggerAttached() && (SDL_TriggerBreakpoint(), true))
#endif

#define GG_VERIFYB(expr, ...)                                                                      \
    (static_cast<bool>(expr) || (__VA_OPT__(GG_ERROR(__VA_ARGS__), ) GG_DEBUG_BREAK, false))

#define GG_VERIFY(expr, ...)                                                                       \
    (static_cast<bool>(expr) || (__VA_OPT__(GG_ERROR(__VA_ARGS__), ) false))

#ifndef NDEBUG
#define GG_ASSERT_ONLY(stmt) stmt
#define GG_ASSERT(expr, ...) void(GG_VERIFYB(expr __VA_OPT__(, ) __VA_ARGS__))
#else
#define GG_ASSERT_ONLY(stmt)
#define GG_ASSERT(expr, ...) ((void)0)
#endif
