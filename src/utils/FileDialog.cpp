#include "utils/FileDialog.hpp"

#include "UtilsInternal.hpp"
#include "core/Localization.hpp"
#include "utils/ExecutablePath.hpp"

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Event.hpp>
#include <imgui-SFML.h>

#if defined(DND_HAS_NFD) && DND_HAS_NFD
#include <nfd.h>
#endif

#if (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fcntl.h>
#include <future>
#include <mutex>
#include <poll.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>
#endif

#include <system_error>

namespace dnd::utils
{

    namespace
    {
        sf::RenderWindow *g_appWindow = nullptr;
        bool g_appFullscreen = false;

        void pumpWindowEvents(sf::RenderWindow &window)
        {
            sf::Event event{};
            while (window.pollEvent(event))
            {
                if (event.type == sf::Event::LostFocus || event.type == sf::Event::GainedFocus)
                    ImGui::SFML::ProcessEvent(window, event);
            }
        }

        /// Скрывает fullscreen-окно на время показа системного диалога, чтобы оно не перекрывало его,
        /// и очищает накопившиеся за время ожидания события ввода.
        class DialogWindowGuard
        {
        public:
            DialogWindowGuard()
            {
                if (g_appWindow && g_appFullscreen)
                {
                    g_appWindow->setVisible(false);
                    pumpWindowEvents(*g_appWindow);
                    m_hidFullscreen = true;
                }
            }

            ~DialogWindowGuard()
            {
                if (!g_appWindow)
                    return;
                if (m_hidFullscreen)
                {
                    g_appWindow->setVisible(true);
                    g_appWindow->requestFocus();
                }
                pumpWindowEvents(*g_appWindow);
            }

            DialogWindowGuard(const DialogWindowGuard &) = delete;
            DialogWindowGuard &operator=(const DialogWindowGuard &) = delete;

        private:
            bool m_hidFullscreen = false;
        };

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

        nfdwindowhandle_t nativeParentWindow(bool allowParent)
        {
            nfdwindowhandle_t handle{};
            handle.type = NFD_WINDOW_HANDLE_TYPE_UNSET;
            handle.handle = nullptr;
            if (!allowParent || !g_appWindow || g_appFullscreen)
                return handle;
#if defined(_WIN32)
            handle.type = NFD_WINDOW_HANDLE_TYPE_WINDOWS;
            handle.handle = static_cast<void *>(g_appWindow->getSystemHandle());
#elif defined(__APPLE__)
            handle.type = NFD_WINDOW_HANDLE_TYPE_COCOA;
            handle.handle = static_cast<void *>(g_appWindow->getSystemHandle());
#endif
            return handle;
        }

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
                out.error = err ? err : core::i18n::tr("file dialog error");
            }
            return out;
        }

        FileDialogResult runNfdOpen(const FileType &type, const std::string &dir, bool allowParent)
        {
            NfdSession session;
            if (!session.ok())
                return {std::nullopt, NFD_GetError() ? NFD_GetError() : core::i18n::tr("cannot open file dialog")};

            const nfdu8filteritem_t filter{core::i18n::tr(type.description), type.extension};
            nfdopendialogu8args_t args{};
            args.filterList = &filter;
            args.filterCount = 1;
            args.defaultPath = dir.empty() ? nullptr : dir.c_str();
            args.parentWindow = nativeParentWindow(allowParent);

            nfdu8char_t *outPath = nullptr;
            const nfdresult_t result = NFD_OpenDialogU8_With(&outPath, &args);
            return finish(result, outPath);
        }

        FileDialogResult runNfdSave(const FileType &type,
                                    const std::string &dir,
                                    const std::string &name,
                                    bool allowParent)
        {
            NfdSession session;
            if (!session.ok())
                return {std::nullopt, NFD_GetError() ? NFD_GetError() : core::i18n::tr("cannot open file dialog")};

            const nfdu8filteritem_t filter{core::i18n::tr(type.description), type.extension};
            nfdsavedialogu8args_t args{};
            args.filterList = &filter;
            args.filterCount = 1;
            args.defaultPath = dir.empty() ? nullptr : dir.c_str();
            args.defaultName = name.empty() ? nullptr : name.c_str();
            args.parentWindow = nativeParentWindow(allowParent);

            nfdu8char_t *outPath = nullptr;
            const nfdresult_t result = NFD_SaveDialogU8_With(&outPath, &args);
            FileDialogResult out = finish(result, outPath);
            ensureSaveExtension(type, out);
            return out;
        }

#if (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
        /// Отдельный постоянный поток для NFD на Linux: GTK3 остаётся на одном потоке,
        /// а главный поток продолжает отвечать на _NET_WM_PING, чтобы система не считала окно зависшим.
        class LinuxNfdWorker
        {
        public:
            static LinuxNfdWorker &instance()
            {
                static LinuxNfdWorker worker;
                return worker;
            }

            template <typename Fn>
            FileDialogResult run(Fn &&fn, sf::RenderWindow *window)
            {
                std::packaged_task<FileDialogResult()> task(std::forward<Fn>(fn));
                std::future<FileDialogResult> fut = task.get_future();
                {
                    std::lock_guard<std::mutex> lock(m_mutex);
                    m_queue.push_back(std::move(task));
                }
                m_cv.notify_one();

                while (fut.wait_for(std::chrono::milliseconds(16)) != std::future_status::ready)
                {
                    if (window)
                        pumpWindowEvents(*window);
                }
                if (window)
                    pumpWindowEvents(*window);
                return fut.get();
            }

        private:
            LinuxNfdWorker() : m_thread([this] { threadMain(); }) {}

            ~LinuxNfdWorker()
            {
                {
                    std::lock_guard<std::mutex> lock(m_mutex);
                    m_stopping = true;
                }
                m_cv.notify_one();
                if (m_thread.joinable())
                    m_thread.join();
            }

            void threadMain()
            {
                for (;;)
                {
                    std::packaged_task<FileDialogResult()> task;
                    {
                        std::unique_lock<std::mutex> lock(m_mutex);
                        m_cv.wait(lock, [this] { return m_stopping || !m_queue.empty(); });
                        if (m_stopping && m_queue.empty())
                            return;
                        task = std::move(m_queue.front());
                        m_queue.pop_front();
                    }
                    task();
                }
            }

            std::mutex m_mutex;
            std::condition_variable m_cv;
            std::deque<std::packaged_task<FileDialogResult()>> m_queue;
            bool m_stopping = false;
            std::thread m_thread;
        };
#endif

#elif (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
        bool runDialogCommand(std::vector<std::string> args, std::string &stdoutText, int &exitCode, std::string &err)
        {
            int pipefd[2]{-1, -1};
            if (::pipe(pipefd) != 0)
            {
                err = core::i18n::tr("cannot create pipe for file dialog");
                return false;
            }

            const pid_t pid = ::fork();
            if (pid < 0)
            {
                ::close(pipefd[0]);
                ::close(pipefd[1]);
                err = core::i18n::tr("cannot fork file dialog process");
                return false;
            }

            if (pid == 0)
            {
                ::close(pipefd[0]);
                (void)::dup2(pipefd[1], STDOUT_FILENO);
                ::close(pipefd[1]);
                const int devNull = ::open("/dev/null", O_WRONLY);
                if (devNull >= 0)
                {
                    (void)::dup2(devNull, STDERR_FILENO);
                    if (devNull > STDERR_FILENO)
                        ::close(devNull);
                }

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
            bool pipeOpen = true;
            char buffer[512];
            while (pipeOpen)
            {
                struct pollfd pfd{pipefd[0], POLLIN, 0};
                const int pr = ::poll(&pfd, 1, 16);
                if (pr > 0 && (pfd.revents & (POLLIN | POLLHUP | POLLERR)))
                {
                    const ssize_t n = ::read(pipefd[0], buffer, sizeof(buffer));
                    if (n > 0)
                        stdoutText.append(buffer, static_cast<std::size_t>(n));
                    else if (n == 0 || errno != EINTR)
                        pipeOpen = false;
                }
                else if (pr < 0 && errno != EINTR)
                {
                    pipeOpen = false;
                }

                if (g_appWindow)
                    pumpWindowEvents(*g_appWindow);
            }
            ::close(pipefd[0]);

            int status = 0;
            for (;;)
            {
                const pid_t waited = ::waitpid(pid, &status, WNOHANG);
                if (waited == pid)
                    break;
                if (waited < 0 && errno != EINTR)
                {
                    err = core::i18n::tr("failed waiting for file dialog process");
                    return false;
                }
                if (g_appWindow)
                    pumpWindowEvents(*g_appWindow);
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }

            while (!stdoutText.empty() && (stdoutText.back() == '\n' || stdoutText.back() == '\r'))
                stdoutText.pop_back();

            if (!WIFEXITED(status))
            {
                err = core::i18n::tr("file dialog process terminated abnormally");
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
                        core::i18n::tr("no file dialog backend found (install zenity, kdialog, or rebuild with libgtk-3-dev)")};
            }

            const std::string dir = detail::toUtf8(startDir);
            const std::string name = save ? normalizeSaveName(type, defaultName) : std::string();
            const char *desc = core::i18n::tr(type.description);

            std::vector<std::string> args;
            if (!zenity.empty())
            {
                args.push_back(zenity);
                args.push_back("--file-selection");
                if (save)
                {
                    args.push_back("--save");
                    args.push_back("--confirm-overwrite");
                    args.push_back(std::string("--title=") + core::i18n::tr("Save file"));
                }
                else
                {
                    args.push_back(std::string("--title=") + core::i18n::tr("Open file"));
                }

                if (!dir.empty() && !name.empty())
                    args.push_back("--filename=" + detail::toUtf8(startDir / detail::fromUtf8(name.c_str())));
                else if (!dir.empty())
                    args.push_back("--filename=" + dir + "/");
                else if (!name.empty())
                    args.push_back("--filename=" + name);

                args.push_back(std::string("--file-filter=") + desc + " (*." + type.extension + ") | *." +
                               type.extension);
                args.push_back(std::string("--file-filter=") + core::i18n::tr("All files") + " | *");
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

                args.push_back(std::string(desc) + " (*." + type.extension + ")");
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
            return {std::nullopt, std::string(core::i18n::tr("file dialog exited with code ")) + std::to_string(exitCode)};
        }
#endif
    } // namespace

    void setDialogWindow(sf::RenderWindow *window, bool fullscreen)
    {
        g_appWindow = window;
        g_appFullscreen = window != nullptr && fullscreen;
    }

    FileDialogResult openFileDialog(const FileType &type, const std::filesystem::path &startDir)
    {
        DialogWindowGuard guard;
#if defined(DND_HAS_NFD) && DND_HAS_NFD
        const std::string dir = detail::toUtf8(startDir);
#if (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
        return LinuxNfdWorker::instance().run(
            [type, dir] { return runNfdOpen(type, dir, false); },
            g_appWindow);
#else
        return runNfdOpen(type, dir, true);
#endif
#elif (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
        return runLinuxFallbackDialog(false, type, startDir, {});
#else
        (void)type;
        (void)startDir;
        return {std::nullopt, core::i18n::tr("native file dialog support is disabled in this build")};
#endif
    }

    FileDialogResult saveFileDialog(const FileType &type, const std::filesystem::path &startDir,
                                    const std::string &defaultName)
    {
        DialogWindowGuard guard;
#if defined(DND_HAS_NFD) && DND_HAS_NFD
        const std::string dir = detail::toUtf8(startDir);
        const std::string name = normalizeSaveName(type, defaultName);
#if (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
        return LinuxNfdWorker::instance().run(
            [type, dir, name] { return runNfdSave(type, dir, name, false); },
            g_appWindow);
#else
        return runNfdSave(type, dir, name, true);
#endif
#elif (defined(__linux__) || defined(__unix__)) && !defined(__APPLE__)
        FileDialogResult out = runLinuxFallbackDialog(true, type, startDir, defaultName);
        ensureSaveExtension(type, out);
        return out;
#else
        (void)type;
        (void)startDir;
        (void)defaultName;
        return {std::nullopt, core::i18n::tr("native file dialog support is disabled in this build")};
#endif
    }

    std::filesystem::path dialogStartDir(const std::filesystem::path &lastFile)
    {
        std::error_code ec;
        if (!lastFile.empty() && lastFile.has_parent_path() && std::filesystem::is_directory(lastFile.parent_path(), ec))
            return lastFile.parent_path();
        return userDataDir();
    }

} // namespace dnd::utils
