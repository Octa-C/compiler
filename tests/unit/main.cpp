#include <cstring>
#include <iostream>

#include "unit.hpp"

namespace unit {

    std::vector<Test> &registry() {
        static std::vector<Test> tests;
        return tests;
    }

    Registrar::Registrar(const char *name, void (*run)()) {
        registry().push_back(Test{name, run});
    }

    int &failures() {
        static int count = 0;
        return count;
    }

    void fail(const char *file, int line, const std::string &message) {
        ++failures();
        std::cerr << file << ":" << line << ": " << message << '\n';
    }

}  // namespace unit

// unit_tests               runs every test
// unit_tests <name>        runs one test
// unit_tests --list        prints the name of every test
int main(int argc, char **argv) {
    const std::vector<unit::Test> &tests = unit::registry();
    if (argc == 2 && std::strcmp(argv[1], "--list") == 0) {
        for (const unit::Test &test : tests) {
            std::cout << test.name << '\n';
        }
        return 0;
    }
    int ran = 0;
    int failed = 0;
    for (const unit::Test &test : tests) {
        if (argc == 2 && test.name != argv[1]) {
            continue;
        }
        const int before = unit::failures();
        test.run();
        ++ran;
        if (unit::failures() != before) {
            ++failed;
            std::cerr << "FAILED " << test.name << '\n';
        }
    }
    if (ran == 0) {
        std::cerr << "no test named '" << (argc == 2 ? argv[1] : "") << "'\n";
        return 2;
    }
    if (argc != 2) {
        std::cout << ran - failed << " of " << ran << " tests passed\n";
    }
    return failed == 0 ? 0 : 1;
}
