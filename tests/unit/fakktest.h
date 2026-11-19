// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - a small portable test framework (chunk 2.13, test T2.15).
//
// The unit tests are plain C++ so they run on macOS, Windows and Linux. A
// test is
//
//   FAKK_TEST(Suite, testName) { XCTAssertEqual(1 + 1, 2); }
//   FAKK_SETUP(Suite) { ... }          // runs before each test of the suite
//
// The assertions keep XCTest's names and meaning: a failure is recorded and
// the test carries on. The optional trailing arguments are a printf format
// and its values. XCTSkip ends the test as skipped.
//
// Two runners execute the registry: tests/unit/XCTestAdapter.mm presents
// every suite to XCTest on macOS (Xcode, xcodebuild test), and
// tests/unit/runner_main.cpp is the fakktests command (CTest on every
// system).
#pragma once

#include <cmath>
#include <cstddef>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace fakktest {

using TestFunction = void (*)();

struct TestCase {
    std::string  suite;
    std::string  name;
    TestFunction body = nullptr;
    const char  *file = "";
    int          line = 0;
};

// Every registered test, in registration order.
std::vector<TestCase> &Registry();
// The set-up function of a suite, or nullptr.
TestFunction SetUpFor(const std::string &suite);

struct Registrar {
    Registrar(const char *suite, const char *name, TestFunction body, const char *file, int line);
};
struct SetUpRegistrar {
    SetUpRegistrar(const char *suite, TestFunction body);
};

// Thrown by XCTSkip; the runners report the test as skipped.
struct Skip {
    std::string message;
};

// How a runner learns of a failed assertion.
using FailureHandler = void (*)(const char *file, int line, const std::string &message);
void SetFailureHandler(FailureHandler handler);
void RecordFailure(const char *file, int line, const std::string &message);

#if defined(__MINGW32__)
__attribute__((format(gnu_printf, 1, 2))) // the build uses MinGW's C99 printf
#elif defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 1, 2)))
#endif
std::string Message(const char *format, ...);
inline std::string Message() { return std::string(); }

// A value as text for failure messages.
template <typename T, typename = void> struct IsStreamable : std::false_type {};
template <typename T>
struct IsStreamable<T, std::void_t<decltype(std::declval<std::ostream &>() << std::declval<const T &>())>> : std::true_type {};
template <typename T, typename = void> struct IsRange : std::false_type {};
template <typename T>
struct IsRange<T, std::void_t<decltype(std::declval<const T &>().begin()), decltype(std::declval<const T &>().end())>>
    : std::true_type {};

template <typename T> std::string Show(const T &value)
{
    if constexpr (std::is_same_v<T, std::string>) {
        return "\"" + value + "\"";
    } else if constexpr (std::is_same_v<T, bool>) {
        return value ? "true" : "false";
    } else if constexpr (std::is_same_v<T, signed char> || std::is_same_v<T, unsigned char> || std::is_same_v<T, char>) {
        return std::to_string(static_cast<int>(value));
    } else if constexpr (IsStreamable<T>::value) {
        std::ostringstream out;
        out << value;
        return out.str();
    } else if constexpr (IsRange<T>::value) {
        std::string out = "{";
        bool        first = true;
        for (const auto &item : value) {
            out += (first ? "" : ", ") + Show(item);
            first = false;
        }
        return out + "}";
    } else {
        return "(value)";
    }
}

void CheckEqual(bool equal, const char *file, int line, const char *what, const std::string &a, const std::string &b,
                const std::string &message);

} // namespace fakktest

#define FAKK_CONCAT_(a, b) a##b
#define FAKK_CONCAT(a, b) FAKK_CONCAT_(a, b)

#define FAKK_TEST(Suite, Name)                                                                                    \
    static void Suite##_##Name();                                                                                 \
    static const fakktest::Registrar FAKK_CONCAT(Suite##_##Name##_registrar_, __LINE__)(#Suite, #Name,             \
                                                                                        Suite##_##Name, __FILE__, \
                                                                                        __LINE__);                \
    static void Suite##_##Name()

#define FAKK_SETUP(Suite)                                                                                         \
    static void Suite##_setUp();                                                                                  \
    static const fakktest::SetUpRegistrar Suite##_setUp_registrar(#Suite, Suite##_setUp);                          \
    static void Suite##_setUp()

#define FAKK_MESSAGE(...) fakktest::Message(__VA_ARGS__)

#define XCTFail(...) fakktest::RecordFailure(__FILE__, __LINE__, "failed: " + FAKK_MESSAGE(__VA_ARGS__))

#define XCTSkip(...) throw fakktest::Skip{FAKK_MESSAGE(__VA_ARGS__)}

#define XCTAssertTrue(condition, ...)                                                                             \
    do {                                                                                                          \
        if (!(condition)) {                                                                                       \
            fakktest::RecordFailure(__FILE__, __LINE__,                                                           \
                                    "XCTAssertTrue(" #condition ") failed " + FAKK_MESSAGE(__VA_ARGS__));         \
        }                                                                                                         \
    } while (0)

#define XCTAssertFalse(condition, ...)                                                                            \
    do {                                                                                                          \
        if ((condition)) {                                                                                        \
            fakktest::RecordFailure(__FILE__, __LINE__,                                                           \
                                    "XCTAssertFalse(" #condition ") failed " + FAKK_MESSAGE(__VA_ARGS__));        \
        }                                                                                                         \
    } while (0)

#define FAKK_COMPARE_(op, name, a, b, ...)                                                                        \
    do {                                                                                                          \
        const auto &fakk_a_ = (a);                                                                                \
        const auto &fakk_b_ = (b);                                                                                \
        fakktest::CheckEqual(static_cast<bool>(fakk_a_ op fakk_b_), __FILE__, __LINE__, name "(" #a ", " #b ")",   \
                             fakktest::Show(fakk_a_), fakktest::Show(fakk_b_), FAKK_MESSAGE(__VA_ARGS__));        \
    } while (0)

#define XCTAssertEqual(a, b, ...) FAKK_COMPARE_(==, "XCTAssertEqual", a, b __VA_OPT__(, ) __VA_ARGS__)
#define XCTAssertNotEqual(a, b, ...) FAKK_COMPARE_(!=, "XCTAssertNotEqual", a, b __VA_OPT__(, ) __VA_ARGS__)
#define XCTAssertGreaterThan(a, b, ...) FAKK_COMPARE_(>, "XCTAssertGreaterThan", a, b __VA_OPT__(, ) __VA_ARGS__)
#define XCTAssertGreaterThanOrEqual(a, b, ...)                                                                    \
    FAKK_COMPARE_(>=, "XCTAssertGreaterThanOrEqual", a, b __VA_OPT__(, ) __VA_ARGS__)
#define XCTAssertLessThan(a, b, ...) FAKK_COMPARE_(<, "XCTAssertLessThan", a, b __VA_OPT__(, ) __VA_ARGS__)
#define XCTAssertLessThanOrEqual(a, b, ...)                                                                       \
    FAKK_COMPARE_(<=, "XCTAssertLessThanOrEqual", a, b __VA_OPT__(, ) __VA_ARGS__)

#define XCTAssertEqualWithAccuracy(a, b, accuracy, ...)                                                           \
    do {                                                                                                          \
        const double fakk_a_ = static_cast<double>(a);                                                            \
        const double fakk_b_ = static_cast<double>(b);                                                            \
        fakktest::CheckEqual(std::fabs(fakk_a_ - fakk_b_) <= static_cast<double>(accuracy), __FILE__, __LINE__,    \
                             "XCTAssertEqualWithAccuracy(" #a ", " #b ", " #accuracy ")", fakktest::Show(fakk_a_), \
                             fakktest::Show(fakk_b_), FAKK_MESSAGE(__VA_ARGS__));                                 \
    } while (0)
