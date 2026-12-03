#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace sf
{
    class RenderWindow;
}

namespace dnd::utils
{

    /// Тип файлов для системного диалога: подпись и расширение без точки (например "dndsc").
    struct FileType
    {
        const char *description;
        const char *extension;
    };

    inline constexpr FileType kScenarioFile{"D&D scenario", "dndsc"};
    inline constexpr FileType kPartyFile{"D&D party", "dndch"};
    inline constexpr FileType kSessionFile{"D&D session", "dndsav"};

    /// Результат системного диалога.
    struct FileDialogResult
    {
        std::optional<std::filesystem::path> path; ///< выбранный файл; пусто — отмена или ошибка
        std::string error;                         ///< непусто, если диалог не удалось открыть
    };

    /// Системное окно «Открыть» (Finder / Проводник / GTK) с полным доступом к файловой системе.
    /// startDir — папка, которая откроется первой (пустая — на усмотрение ОС).
    FileDialogResult openFileDialog(const FileType &type, const std::filesystem::path &startDir = {});

    /// Системное окно «Сохранить как». ОС сама спрашивает о перезаписи существующего файла.
    /// Если пользователь не указал расширение, оно добавляется автоматически.
    FileDialogResult saveFileDialog(const FileType &type, const std::filesystem::path &startDir = {},
                                    const std::string &defaultName = {});

    /// Папка, с которой стоит начинать диалог: папка последнего файла, иначе каталог программы.
    std::filesystem::path dialogStartDir(const std::filesystem::path &lastFile);

    /// Привязывает главное окно приложения к системным диалогам:
    /// скрывает fullscreen-окно на время диалога и прокачивает события ОС (чтобы не срабатывало «Не отвечает» на Linux).
    void setDialogWindow(sf::RenderWindow *window, bool fullscreen = false);

} // namespace dnd::utils
