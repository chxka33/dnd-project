#include "utils/FileManager.hpp"

#include "UtilsInternal.hpp"
#include "core/Localization.hpp"
#include "utils/FileDialog.hpp"

#include <cerrno>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#elif defined(__APPLE__)
#include <crt_externs.h>
#include <spawn.h>
#include <sys/wait.h>
#elif (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace dnd::utils
{
    namespace fs = std::filesystem;

    namespace
    {
        void setError(std::string *outError, std::string message)
        {
            if (outError)
                *outError = std::move(message);
        }

        fs::path normalizePath(const fs::path &path)
        {
            std::error_code ec;
            fs::path resolved = fs::absolute(path, ec);
            if (ec || resolved.empty())
                resolved = path;
            resolved = resolved.lexically_normal();
            resolved.make_preferred();
            return resolved;
        }

        bool launchFileManager(const FileManagerLaunch &launch, std::string *outError)
        {
#if defined(_WIN32)
            const std::wstring nativeTarget = launch.target.wstring();
            HINSTANCE res = nullptr;
            if (launch.action == FileManagerAction::RevealFile)
            {
                const std::wstring args = L"/select,\"" + nativeTarget + L"\"";
                res = ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
            }
            else
            {
                res = ShellExecuteW(nullptr, L"open", nativeTarget.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }

            const INT_PTR code = reinterpret_cast<INT_PTR>(res);
            if (code <= 32)
            {
                setError(outError, std::string(core::i18n::tr("ShellExecuteW failed (code ")) + std::to_string(code) + ").");
                return false;
            }
            return true;
#elif defined(__APPLE__)
            std::string bin = "/usr/bin/open";
            std::string revealFlag = "-R";
            std::string pathArg = detail::toUtf8(launch.target);

            std::vector<char *> argv;
            argv.push_back(bin.data());
            if (launch.action == FileManagerAction::RevealFile)
                argv.push_back(revealFlag.data());
            argv.push_back(pathArg.data());
            argv.push_back(nullptr);

            pid_t pid = 0;
            const int spawnErr = ::posix_spawn(&pid, bin.c_str(), nullptr, nullptr, argv.data(), *_NSGetEnviron());
            if (spawnErr != 0)
            {
                setError(outError, std::string(core::i18n::tr("Failed to launch Finder (posix_spawn error ")) + std::to_string(spawnErr) + ").");
                return false;
            }

            int status = 0;
            while (::waitpid(pid, &status, 0) < 0)
            {
                if (errno != EINTR)
                {
                    setError(outError, core::i18n::tr("Failed while waiting for Finder launcher."));
                    return false;
                }
            }
            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
            {
                setError(outError, std::string(core::i18n::tr("Finder could not open: ")) + pathArg);
                return false;
            }
            return true;
#elif (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
            std::string launcher = detail::findExecutableInPath("xdg-open");
            if (launcher.empty())
            {
                setError(outError, core::i18n::tr("File manager launcher 'xdg-open' was not found in PATH."));
                return false;
            }

            const fs::path dirToOpen = (launch.action == FileManagerAction::RevealFile && launch.target.has_parent_path())
                                           ? launch.target.parent_path()
                                           : launch.target;
            std::string dirArg = detail::toUtf8(dirToOpen);
            char *const argv[] = {launcher.data(), dirArg.data(), nullptr};

            const pid_t pid = ::fork();
            if (pid < 0)
            {
                setError(outError, core::i18n::tr("Failed to fork file manager launcher."));
                return false;
            }
            if (pid == 0)
            {
                const pid_t grandchild = ::fork();
                if (grandchild < 0)
                    ::_exit(1);
                if (grandchild > 0)
                    ::_exit(0);

                (void)::setsid();
                const int devNull = ::open("/dev/null", O_RDWR);
                if (devNull >= 0)
                {
                    (void)::dup2(devNull, STDIN_FILENO);
                    (void)::dup2(devNull, STDOUT_FILENO);
                    (void)::dup2(devNull, STDERR_FILENO);
                    if (devNull > STDERR_FILENO)
                        (void)::close(devNull);
                }
                ::execv(launcher.c_str(), argv);
                ::_exit(127);
            }

            int status = 0;
            while (::waitpid(pid, &status, 0) < 0)
            {
                if (errno != EINTR)
                {
                    setError(outError, core::i18n::tr("Failed while waiting for file manager launcher."));
                    return false;
                }
            }
            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
            {
                setError(outError, core::i18n::tr("Failed to start xdg-open."));
                return false;
            }
            return true;
#else
            (void)launch;
            setError(outError, core::i18n::tr("Opening file manager is not supported on this OS."));
            return false;
#endif
        }
    } // namespace

    const char *fileManagerName()
    {
#if defined(__APPLE__)
        return core::i18n::tr("Finder");
#elif defined(_WIN32)
        return core::i18n::tr("Explorer");
#else
        return core::i18n::tr("File Manager");
#endif
    }

    const char *openInFileManagerLabel()
    {
#if defined(__APPLE__)
        return core::i18n::tr("Open in Finder");
#elif defined(_WIN32)
        return core::i18n::tr("Open in Explorer");
#else
        return core::i18n::tr("Open in File Manager");
#endif
    }

    std::optional<FileManagerLaunch> resolveFileManagerLaunch(const fs::path &target,
                                                              std::string *outError,
                                                              bool createDirIfMissing)
    {
        if (target.empty())
        {
            setError(outError, core::i18n::tr("Path is empty."));
            return std::nullopt;
        }

        const fs::path resolved = normalizePath(target);
        std::error_code ec;

        if (fs::is_regular_file(resolved, ec))
            return FileManagerLaunch{FileManagerAction::RevealFile, resolved};

        if (fs::is_directory(resolved, ec))
            return FileManagerLaunch{FileManagerAction::OpenDirectory, resolved};

        if (createDirIfMissing)
        {
            fs::create_directories(resolved, ec);
            if (!ec && fs::is_directory(resolved, ec))
                return FileManagerLaunch{FileManagerAction::OpenDirectory, resolved};
            setError(outError, std::string(core::i18n::tr("Cannot create directory: ")) +
                                   (ec ? ec.message() : detail::toUtf8(resolved)));
            return std::nullopt;
        }

        setError(outError, std::string(core::i18n::tr("Path does not exist: ")) + detail::toUtf8(resolved));
        return std::nullopt;
    }

    fs::path resolveSaveLocationTarget(const fs::path &lastFile)
    {
        std::error_code ec;
        if (!lastFile.empty() && fs::is_regular_file(lastFile, ec))
            return lastFile;
        return dialogStartDir(lastFile);
    }

    bool openInFileManager(const fs::path &target, std::string *outError, bool createDirIfMissing)
    {
        if (outError)
            outError->clear();

        const std::optional<FileManagerLaunch> launch =
            resolveFileManagerLaunch(target, outError, createDirIfMissing);
        if (!launch)
            return false;
        return launchFileManager(*launch, outError);
    }

    bool openSaveLocationInFileManager(const fs::path &lastFile, std::string *outError)
    {
        return openInFileManager(resolveSaveLocationTarget(lastFile), outError, false);
    }

} // namespace dnd::utils
