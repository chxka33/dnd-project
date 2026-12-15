#pragma once

#include <string>

namespace dnd::core
{

    /// Пользовательские настройки приложения.
    struct AppConfig
    {
        unsigned width = 1920;
        unsigned height = 1080;
        unsigned fps = 120;
        std::string title = "D&D Project";
        std::string assetRoot = "assets";

        /// Ручной масштаб интерфейса. 0 — автоматически подстраивать под размер окна.
        /// Значение можно изменить в меню Options, переопределив автоматический масштаб.
        float uiScale = 0.f;

        /// Каталоги данных. Пока зарезервировано: файлы сохраняются в каталоге пользовательских данных (utils::userDataDir()).
        std::string campaignDir;
        std::string saveDir;

        static constexpr int kMinAutosaveIntervalMinutes = 1;
        static constexpr int kMaxAutosaveIntervalMinutes = 1440;

        /// Автосохранение файлов с заданным интервалом в минутах.
        bool autosaveEnabled = false;
        int autosaveIntervalMinutes = 5;

        enum class ScreenMode
        {
            Windowed,
            Fullscreen,
            Borderless
        };
        ScreenMode screenMode = ScreenMode::Borderless;

        /// Язык интерфейса. Переключается в Options и сохраняется в settings.json.
        enum class Language
        {
            English,
            Russian
        };
        Language language = Language::English;

        /// Шрифт интерфейса. Выбирается в Options и сохраняется в settings.json.
        enum class UiFont
        {
            Alegreya,
            PressStart2P
        };
        UiFont uiFont = UiFont::Alegreya;
    };

} // namespace dnd::core
