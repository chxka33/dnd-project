#pragma once

#include <filesystem>
#include <string>
#include <system_error>

#if (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
#include <cstdlib>
#include <unistd.h>
#endif

namespace dnd::utils::detail
{
    inline std::string toUtf8(const std::filesystem::path &path)
    {
        const auto u8 = path.u8string();
        return std::string(u8.begin(), u8.end());
    }

    inline std::filesystem::path fromUtf8(const char *text)
    {
        return std::filesystem::u8path(text);
    }

#if (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
    inline std::string findExecutableInPath(const char *name)
    {
        const char *rawPath = std::getenv("PATH");
        if (!rawPath || !*rawPath)
            return {};

        const std::string pathEnv(rawPath);
        std::size_t start = 0;
        while (start <= pathEnv.size())
        {
            const std::size_t end = pathEnv.find(':', start);
            const std::string segment = end == std::string::npos
                                            ? pathEnv.substr(start)
                                            : pathEnv.substr(start, end - start);
            if (!segment.empty())
            {
                const std::filesystem::path candidate = std::filesystem::path(segment) / name;
                std::error_code ec;
                if (std::filesystem::is_regular_file(candidate, ec) && ::access(candidate.c_str(), X_OK) == 0)
                    return candidate.string();
            }
            if (end == std::string::npos)
                break;
            start = end + 1;
        }
        return {};
    }
#endif

} // namespace dnd::utils::detail
