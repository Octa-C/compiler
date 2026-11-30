#pragma once

#include <sstream>
#include <string>
#include <vector>

// A small test harness. A test is a function defined with TEST(name). It runs the code under
// test and reports every failed check with its file and line. A failed check does not stop
// the test, so one run shows every failure of that test.

namespace unit {

    /**
     * @brief A registered test.
     */
    struct Test {
        std::string name;  ///< the name given to TEST
        void (*run)();     ///< the function that runs the checks
    };

    /**
     * @brief Returns the list of every test, in the order they were registered.
     */
    std::vector<Test> &registry();

    /**
     * @brief Adds a test to the registry when it is constructed.
     */
    struct Registrar {
        Registrar(const char *name, void (*run)());
    };

    /**
     * @brief Records a failed check and prints it to standard error.
     *
     * @param file The source file of the check.
     * @param line The line of the check.
     * @param message What the check was, with the values that differed.
     */
    void fail(const char *file, int line, const std::string &message);

    /**
     * @brief Tells how many checks have failed since the counter was last reset.
     */
    int &failures();

    /**
     * @brief Writes a value to a string, for the failure message of a check.
     */
    template <typename T> std::string show(const T &value) {
        std::ostringstream out;
        out << value;
        return out.str();
    }

    /**
     * @brief Tells whether a text contains another one.
     */
    inline bool contains(const std::string &text, const std::string &part) {
        return text.find(part) != std::string::npos;
    }

}  // namespace unit

#define TEST(name)                                                                                 \
    static void name();                                                                            \
    static const unit::Registrar registrar_##name(#name, name);                                    \
    static void name()

// CHECK(condition) fails when the condition is false.
#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            unit::fail(__FILE__, __LINE__, "CHECK(" #condition ")");                               \
        }                                                                                          \
    } while (false)

// CHECK_EQ(actual, expected) fails when the two values differ, and prints both. The values are
// copied, so that a reference into a temporary does not dangle.
#define CHECK_EQ(actual, expected)                                                                 \
    do {                                                                                           \
        const auto actualValue_ = (actual);                                                        \
        const auto expectedValue_ = (expected);                                                    \
        if (!(actualValue_ == expectedValue_)) {                                                   \
            unit::fail(__FILE__, __LINE__,                                                         \
                       "CHECK_EQ(" #actual ", " #expected ")\n    actual:   " +                    \
                           unit::show(actualValue_) +                                              \
                           "\n    expected: " + unit::show(expectedValue_));                       \
        }                                                                                          \
    } while (false)

// CHECK_CONTAINS(text, part) fails when the text does not contain the part, and prints the text.
#define CHECK_CONTAINS(text, part)                                                                 \
    do {                                                                                           \
        const std::string textValue_ = (text);                                                     \
        if (!unit::contains(textValue_, (part))) {                                                 \
            unit::fail(__FILE__, __LINE__,                                                         \
                       "CHECK_CONTAINS(" #text ", " #part ")\n    text: " + textValue_);           \
        }                                                                                          \
    } while (false)
