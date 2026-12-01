#include "utils/FileDialog.hpp"

#include "utils/ExecutablePath.hpp"

#include <nfd.h>

#include <system_error>

namespace dnd::utils
{

    namespace
    {
        std::string toUtf8(const std::filesystem::path &path)
        {
            const auto u8 = path.u8string();
            return std::string(u8.begin(), u8.end());
        }

        std::filesystem::path fromUtf8(const char *text)
        {
            return std::filesystem::u8path(text);
        }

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
                out.path = fromUtf8(outPath);
                NFD_FreePathU8(outPath);
            }
            else if (result == NFD_ERROR)
            {
                const char *err = NFD_GetError();
                out.error = err ? err : "file dialog error";
            }
            return out;
        }
    } // namespace

    FileDialogResult openFileDialog(const FileType &type, const std::filesystem::path &startDir)
    {
        NfdSession session;
        if (!session.ok())
            return {std::nullopt, NFD_GetError() ? NFD_GetError() : "cannot open file dialog"};

        const nfdu8filteritem_t filter{type.description, type.extension};
        const std::string dir = toUtf8(startDir);
        nfdu8char_t *outPath = nullptr;
        const nfdresult_t result = NFD_OpenDialogU8(&outPath, &filter, 1, dir.empty() ? nullptr : dir.c_str());
        return finish(result, outPath);
    }

    FileDialogResult saveFileDialog(const FileType &type, const std::filesystem::path &startDir,
                                    const std::string &defaultName)
    {
        NfdSession session;
        if (!session.ok())
            return {std::nullopt, NFD_GetError() ? NFD_GetError() : "cannot open file dialog"};

        const nfdu8filteritem_t filter{type.description, type.extension};
        const std::string dir = toUtf8(startDir);
        std::string name = defaultName;
        if (!name.empty() && std::filesystem::u8path(name).extension().empty())
            name += std::string(".") + type.extension;

        nfdu8char_t *outPath = nullptr;
        const nfdresult_t result = NFD_SaveDialogU8(&outPath, &filter, 1, dir.empty() ? nullptr : dir.c_str(),
                                                    name.empty() ? nullptr : name.c_str());
        FileDialogResult out = finish(result, outPath);
        if (out.path && out.path->extension().empty())
            out.path->replace_extension(type.extension);
        return out;
    }

    std::filesystem::path dialogStartDir(const std::filesystem::path &lastFile)
    {
        std::error_code ec;
        if (!lastFile.empty() && lastFile.has_parent_path() && std::filesystem::is_directory(lastFile.parent_path(), ec))
            return lastFile.parent_path();
        return executableDir();
    }

} // namespace dnd::utils
