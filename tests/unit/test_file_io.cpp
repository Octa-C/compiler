#include <cstdio>
#include <fstream>
#include <string>

#include "file_io.hpp"
#include "unit.hpp"

namespace {

    /**
     * Writes a file in the directory for temporary files, and gives its path.
     */
    std::string write(const std::string &name, const std::string &content) {
        const std::string path = "unit_tests_" + name;
        std::ofstream file(path, std::ios::binary);
        file << content;
        return path;
    }

}  // namespace

TEST(file_io_a_file_is_read_whole) {
    const std::string path = write("whole.txt", "line one\nline two\n");
    const std::optional<std::string> text = octac::utils::readFile(path);
    std::remove(path.c_str());
    CHECK(text.has_value());
    CHECK_EQ(text.value(), "line one\nline two\n");
}

TEST(file_io_an_empty_file_is_an_empty_text) {
    const std::string path = write("empty.txt", "");
    const std::optional<std::string> text = octac::utils::readFile(path);
    std::remove(path.c_str());
    CHECK(text.has_value());
    CHECK_EQ(text.value(), "");
}

TEST(file_io_bytes_are_not_changed) {
    const std::string content("a\r\nb\0c", 6);
    const std::string path = write("bytes.bin", content);
    const std::optional<std::string> text = octac::utils::readFile(path);
    std::remove(path.c_str());
    CHECK(text.has_value());
    CHECK(text.value() == content);
}

TEST(file_io_a_missing_file_gives_nothing) {
    CHECK(!octac::utils::readFile("unit_tests_does_not_exist.txt").has_value());
}
