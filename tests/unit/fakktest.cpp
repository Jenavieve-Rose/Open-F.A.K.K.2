// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - a small portable test framework (chunk 2.13, test T2.15).
#include "fakktest.h"

#include <cstdarg>
#include <cstdio>
#include <map>

namespace fakktest {

namespace {

std::map<std::string, TestFunction> &SetUps()
{
    static std::map<std::string, TestFunction> setUps;
    return setUps;
}

void PrintFailure(const char *file, int line, const std::string &message)
{
    std::fprintf(stderr, "%s:%d: error: %s\n", file, line, message.c_str());
}

FailureHandler &Handler()
{
    static FailureHandler handler = PrintFailure;
    return handler;
}

} // namespace

std::vector<TestCase> &Registry()
{
    static std::vector<TestCase> tests;
    return tests;
}

TestFunction SetUpFor(const std::string &suite)
{
    auto it = SetUps().find(suite);
    return it == SetUps().end() ? nullptr : it->second;
}

Registrar::Registrar(const char *suite, const char *name, TestFunction body, const char *file, int line)
{
    Registry().push_back({suite, name, body, file, line});
}

SetUpRegistrar::SetUpRegistrar(const char *suite, TestFunction body) { SetUps()[suite] = body; }

void SetFailureHandler(FailureHandler handler) { Handler() = handler ? handler : PrintFailure; }

void RecordFailure(const char *file, int line, const std::string &message) { Handler()(file, line, message); }

std::string Message(const char *format, ...)
{
    if (!format) {
        return std::string();
    }
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    const int length = std::vsnprintf(nullptr, 0, format, copy);
    va_end(copy);
    std::string out;
    if (length > 0) {
        out.resize(static_cast<size_t>(length) + 1);
        std::vsnprintf(out.data(), out.size(), format, args);
        out.resize(static_cast<size_t>(length));
    }
    va_end(args);
    return out;
}

void CheckEqual(bool equal, const char *file, int line, const char *what, const std::string &a, const std::string &b,
                const std::string &message)
{
    if (!equal) {
        RecordFailure(file, line, std::string(what) + " failed: (" + a + ") vs (" + b + ") " + message);
    }
}

} // namespace fakktest
