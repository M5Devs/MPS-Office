// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal assertion helpers shared by the core test executables.
#pragma once

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace mps::test {

inline int g_checks = 0;
inline int g_failures = 0;

inline void check(bool condition, const char* expression, const char* file, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
    }
}

inline int summary(const char* name) {
    std::printf("%s: %d checks, %d failure(s)\n", name, g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

/// Scratch directory that removes itself on destruction.
class TempDir {
public:
    explicit TempDir(std::string name) {
        path_ = std::filesystem::temp_directory_path() / std::move(name);
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
    }

    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    std::filesystem::path file(const std::string& name, const std::string& contents) const {
        const auto target = path_ / name;
        std::ofstream out(target, std::ios::binary);
        out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        return target;
    }

    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

}  // namespace mps::test

#define CHECK(expr) ::mps::test::check((expr), #expr, __FILE__, __LINE__)
