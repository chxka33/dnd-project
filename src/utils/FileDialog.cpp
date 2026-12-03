#include "utils/FileDialog.hpp"

#include "UtilsInternal.hpp"
#include "utils/ExecutablePath.hpp"

#if defined(DND_HAS_NFD) && DND_HAS_NFD
#include <nfd.h>
#elif (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
#include <cerrno>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#endif

#include <system_error>

namespace dnd::utils
{

    namespace
    {
#if (defined(DND_HAS_NFD) && DND_HAS_NFD) || ((defined(__linux__) || defined(__unix__)) && !defined(__APPLE__))
        std::string normalizeSaveName(const FileType &type, const std::string &defaultName)
        {
            std::string name = defaultName;
            if (!name.empty() && std::filesystem::u8path(name).extension().empty())
                name += std::string(".") + type.extension;
            return name;
        }

        void ensureSaveExtension(const FileType &type, FileDialogResult &out)
        {
            if (out.path && out.path->extension().empty())
                out.path->replace_extension(type.extension);
        }
#endif

#if defined(DND_HAS_NFD) && DND_HAS_NFD
        /// NFD_Init / NFD_Quit на время одного диалога.
        class NfdSession
        {
        public:
            NfdSession() : m_ok(NFD_Init() == NFD_OKAY) {}
            ~NfdSession()
            {
                if (m_ok)
                    NFD_Quit();
            }
            NfdSession(const NfdSession &) = delete;
            NfdSession &operator=(const NfdSession &) = delete;

            bool ok() const { return m_ok; }

        private:
            bool m_ok;
        };

        FileDialogResult finish(nfdresult_t result, nfdu8char_t *outPath)
        {
            FileDialogResult out;
            if (result == NFD_OKAY && outPath)
            {
                out.path = detail::fromUtf8(outPath);
                NFD_FreePathU8(outPath);
            }
            else if (result == NFD_ERROR)
            {
                const char *err = NFD_GetError();
                out.error = err ? err : "file dialog error";
            }
            return out;
        }
#elif (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
        bool runDialogCommand(std::vector<std::string> args, std::string &stdoutText, int &exitCode, std::string &err)
        {
            int pipefd[2]{-1, -1};
            if (::pipe(pipefd) != 0)
            {
                err = "cannot create pipe for file dialog";
                return false;
            }

            const pid_t pid = ::fork();
            if (pid < 0)
            {
                ::close(pipefd[0]);
                ::close(pipefd[1]);
                err = "cannot fork file dialog process";
                return false;
            }

            if (pid == 0)
            {
                ::close(pipefd[0]);
                (void)::dup2(pipefd[1], STDOUT_FILENO);
                ::close(pipefd[1]);

                std::vector<char *> argv;
                argv.reserve(args.size() + 1);
                for (std::string &arg : args)
                    argv.push_back(arg.data());
                argv.push_back(nullptr);

                ::execv(args[0].c_str(), argv.data());
                ::_exit(127);
            }

            ::close(pipefd[1]);
            stdoutText.clear();
            char buffer[512];
            for (;;)
            {
                const ssize_t n = ::read(pipefd[0], buffer, sizeof(buffer));
                if (n > 0)
                {
                    stdoutText.append(buffer, static_cast<std::size_t>(n));
                }
                else if (n == 0)
                {
                    break;
                }
                else if (errno != EINTR)
                {
                    break;
                }
            }
            ::close(pipefd[0]);

            int status = 0;
            while (::waitpid(pid, &status, 0) < 0)
            {
                if (errno != EINTR)
                {
                    err = "failed waiting for file dialog process";
                    return false;
                }
            }

            while (!stdoutText.empty() && (stdoutText.back() == '\n' || stdoutText.back() == '\r'))
                stdoutText.pop_back();

            if (!WIFEXITED(status))
            {
                err = "file dialog process terminated abnormally";
                return false;
            }
            exitCode = WEXITSTATUS(status);
            return true;
        }

        FileDialogResult runLinuxFallbackDialog(bool save,
                                                const FileType &type,
                                                const std::filesystem::path &startDir,
                                                const std::string &defaultName)
        {
            const std::string zenity = detail::findExecutableInPath("zenity");
            const std::string kdialog = zenity.empty() ? detail::findExecutableInPath("kdialog") : std::string();
            if (zenity.empty() && kdialog.empty())
            {
                return {std::nullopt,
                        "no file dialog backend found (install zenity, kdialog, or rebuild with libgtk-3-dev)"};
            }

            const std::string dir = detail::toUtf8(startDir);
            const std::string name = save ? normalizeSaveName(type, defaultName) : std::string();

            std::vector<std::string> args;
            if (!zenity.empty())
            {
                args.push_back(zenity);
                args.push_back("--file-selection");
                if (save)
                {
                    args.push_back("--save");
                    args.push_back("--confirm-overwrite");
                    args.push_back("--title=Save file");
                }
                else
                {
                    args.push_back("--title=Open file");
                }

                if (!dir.empty() && !name.empty())
                    args.push_back("--filename=" + detail::toUtf8(startDir / detail::fromUtf8(name.c_str())));
                else if (!dir.empty())
                    args.push_back("--filename=" + dir + "/");
                else if (!name.empty())
                    args.push_back("--filename=" + name);

                args.push_back(std::string("--file-filter=") + type.description + " (*." + type.extension + ") | *." +
                               type.extension);
                args.push_back("--file-filter=All files | *");
            }
            else
            {
                args.push_back(kdialog);
                args.push_back(save ? "--getsavefilename" : "--getopenfilename");

                if (!dir.empty() && !name.empty())
                    args.push_back(detail::toUtf8(startDir / detail::fromUtf8(name.c_str())));
                else if (!dir.empty())
                    args.push_back(dir);
                else if (!name.empty())
                    args.push_back(name);
                else
                    args.push_back(".");

                args.push_back(std::string(type.description) + " (*." + type.extension + ")");
            }

            std::string selected;
            int exitCode = 1;
            std::string err;
            if (!runDialogCommand(std::move(args), selected, exitCode, err))
                return {std::nullopt, err};

            if (exitCode == 0 && !selected.empty())
                return {detail::fromUtf8(selected.c_str()), {}};
            if (exitCode == 1 || (!zenity.empty() && exitCode == 5))
                return {};
            return {std::nullopt, "file dialog exited with code " + std::to_string(exitCode)};
        }
#endif
    } // namespace

    FileDialogResult openFileDialog(const FileType &type, const std::filesystem::path &startDir)
    {
#if defined(DND_HAS_NFD) && DND_HAS_NFD
        NfdSession session;
        if (!session.ok())
            return {std::nullopt, NFD_GetError() ? NFD_GetError() : "cannot open file dialog"};

        const nfdu8filteritem_t filter{type.description, type.extension};
        const std::string dir = detail::toUtf8(startDir);
        nfdu8char_t *outPath = nullptr;
        const nfdresult_t result = NFD_OpenDialogU8(&outPath, &filter, 1, dir.empty() ? nullptr : dir.c_str());
        return finish(result, outPath);
#elif (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
        return runLinuxFallbackDialog(false, type, startDir, {});
#else
        (void)type;
        (void)startDir;
        return {std::nullopt, "native file dialog support is disabled in this build"};
#endif
    }

    FileDialogResult saveFileDialog(const FileType &type, const std::filesystem::path &startDir,
                                    const std::string &defaultName)
    {
#if defined(DND_HAS_NFD) && DND_HAS_NFD
        NfdSession session;
        if (!session.ok())
            return {std::nullopt, NFD_GetError() ? NFD_GetError() : "cannot open file dialog"};

        const nfdu8filteritem_t filter{type.description, type.extension};
        const std::string dir = detail::toUtf8(startDir);
        const std::string name = normalizeSaveName(type, defaultName);

        nfdu8char_t *outPath = nullptr;
        const nfdresult_t result = NFD_SaveDialogU8(&outPath, &filter, 1, dir.empty() ? nullptr : dir.c_str(),
                                                    name.empty() ? nullptr : name.c_str());
        FileDialogResult out = finish(result, outPath);
        ensureSaveExtension(type, out);
        return out;
#elif (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
        FileDialogResult out = runLinuxFallbackDialog(true, type, startDir, defaultName);
        ensureSaveExtension(type, out);
        return out;
#else
        (void)type;
        (void)startDir;
        (void)defaultName;
        return {std::nullopt, "native file dialog support is disabled in this build"};
#endif
    }

    std::filesystem::path dialogStartDir(const std::filesystem::path &lastFile)
    {
        std::error_code ec;
        if (!lastFile.empty() && lastFile.has_parent_path() && std::filesystem::is_directory(lastFile.parent_path(), ec))
            return lastFile.parent_path();
        return executableDir();
    }

} // namespace dnd::utils
