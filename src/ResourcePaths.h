#pragma once

#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#if defined(_WIN32) || defined(_WIN64)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

#ifndef GLUE_INSTALL_LIBDIR
#define GLUE_INSTALL_LIBDIR "lib"
#endif

class ResourcePaths {
public:
    ResourcePaths() : builtinLibrariesPath_(findBuiltinLibrariesPath()) {}

    const std::filesystem::path& builtinLibrariesPath() const {
        return builtinLibrariesPath_;
    }

    std::filesystem::path runtimeSourcePath() const {
        return builtinLibrariesPath_.empty() ? std::filesystem::path{} : builtinLibrariesPath_ / "runtime.c";
    }

private:
    std::filesystem::path builtinLibrariesPath_;

    static std::filesystem::path executablePath() {
#if defined(_WIN32) || defined(_WIN64)
        std::vector<wchar_t> buffer(32768);
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0 || length >= buffer.size()) {
            return {};
        }
        return std::filesystem::path(std::wstring(buffer.data(), length));
#elif defined(__APPLE__)
        uint32_t length = 0;
        _NSGetExecutablePath(nullptr, &length);
        if (length == 0) {
            return {};
        }
        std::vector<char> buffer(length);
        if (_NSGetExecutablePath(buffer.data(), &length) != 0) {
            return {};
        }
        return std::filesystem::path(buffer.data());
#elif defined(__linux__)
        for (std::size_t capacity = 1024; capacity <= 1024 * 1024; capacity *= 2) {
            std::vector<char> buffer(capacity);
            const ssize_t length = readlink("/proc/self/exe", buffer.data(), buffer.size());
            if (length < 0) {
                return {};
            }
            if (static_cast<std::size_t>(length) < buffer.size()) {
                return std::filesystem::path(std::string(buffer.data(), static_cast<std::size_t>(length)));
            }
        }
        return {};
#else
        return {};
#endif
    }

    static std::filesystem::path canonicalize(const std::filesystem::path& path) {
        std::error_code ec;
        const std::filesystem::path canonical = std::filesystem::weakly_canonical(path, ec);
        return ec ? path.lexically_normal() : canonical;
    }

    static bool hasGlueResources(const std::filesystem::path& directory) {
        std::error_code ec;
        if (!std::filesystem::is_directory(directory, ec) || ec) {
            return false;
        }
        ec.clear();
        if (std::filesystem::is_regular_file(directory / "runtime.c", ec) && !ec) {
            return true;
        }
        ec.clear();
        return std::filesystem::is_regular_file(directory / "core.glue", ec) && !ec;
    }

    static void addInstallCandidates(std::vector<std::filesystem::path>& candidates,
                                     const std::filesystem::path& prefix) {
        candidates.push_back(prefix / GLUE_INSTALL_LIBDIR / "glue");
        candidates.push_back(prefix / "lib" / "glue");
        candidates.push_back(prefix / "lib64" / "glue");
    }

    static std::filesystem::path findBuiltinLibrariesPath() {
        std::vector<std::filesystem::path> candidates;

        if (const char* glueHome = std::getenv("GLUE_HOME"); glueHome && *glueHome) {
            const std::filesystem::path prefix(glueHome);
            addInstallCandidates(candidates, prefix);
            candidates.push_back(prefix / "libs");
        }

        const std::filesystem::path executable = executablePath();
        if (!executable.empty()) {
            const std::filesystem::path executableDirectory = executable.parent_path();
            candidates.push_back(executableDirectory / "libs");

            std::filesystem::path installPrefix = executableDirectory.parent_path();
            while (!installPrefix.empty()) {
                addInstallCandidates(candidates, installPrefix);
                const std::filesystem::path parent = installPrefix.parent_path();
                if (parent == installPrefix) {
                    break;
                }
                installPrefix = parent;
            }
        }

        for (const std::filesystem::path& candidate : candidates) {
            if (hasGlueResources(candidate)) {
                return canonicalize(candidate);
            }
        }
        return {};
    }
};