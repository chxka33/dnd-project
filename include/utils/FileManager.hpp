#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace dnd::utils
{

    /// Действие при открытии файлового менеджера ОС.
    enum class FileManagerAction
    {
        OpenDirectory,
        RevealFile
    };

    /// Нормализованная цель запуска системного файлового менеджера.
    struct FileManagerLaunch
    {
        FileManagerAction action = FileManagerAction::OpenDirectory;
        std::filesystem::path target;
    };

    /// Название системного файлового менеджера для текущей ОС (Finder / Explorer / File Manager).
    const char *fileManagerName();

    /// Подпись для кнопки открытия в системном файловом менеджере текущей ОС.
    const char *openInFileManagerLabel();

    /// Проверяет и нормализует путь перед запуском файлового менеджера ОС.
    /// Для существующего файла выбирает RevealFile, для папки — OpenDirectory.
    /// Если createDirIfMissing == true и пути ещё нет, создаёт каталог.
    std::optional<FileManagerLaunch> resolveFileManagerLaunch(const std::filesystem::path &target,
                                                              std::string *outError = nullptr,
                                                              bool createDirIfMissing = false);

    /// Подбирает цель для открытия места сохранения/загрузки:
    /// если файл lastFile существует — выделяет его, иначе открывает папку dialogStartDir(lastFile).
    std::filesystem::path resolveSaveLocationTarget(const std::filesystem::path &lastFile);

    /// Открывает папку или выделяет файл в системном файловом менеджере текущей ОС
    /// (Finder на macOS, Проводник на Windows, xdg-open на Linux).
    bool openInFileManager(const std::filesystem::path &target,
                           std::string *outError = nullptr,
                           bool createDirIfMissing = false);

    /// Открывает в системном файловом менеджере последний файл (если он существует)
    /// либо папку для сохранения по умолчанию.
    bool openSaveLocationInFileManager(const std::filesystem::path &lastFile,
                                       std::string *outError = nullptr);

} // namespace dnd::utils
