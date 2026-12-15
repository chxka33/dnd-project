#include "core/OptionsState.hpp"

#include "core/Application.hpp"
#include "core/Icons.hpp"
#include "core/Localization.hpp"
#include "core/SettingsSerializer.hpp"
#include "core/Theme.hpp"
#include "core/UiScale.hpp"
#include "gui/Widgets.hpp"

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/VideoMode.hpp>

#include <imgui.h>

#include <cstdarg>

#include <algorithm>
#include <filesystem>
#include <utility>

namespace dnd::core
{

    namespace
    {
        /// Приглушённый текст с переносом по ширине окна: длинные подсказки не обрезаются
        /// (особенно заметно с широким пиксельным шрифтом).
        void disabledWrapped(const char *fmt, ...)
        {
            va_list args;
            va_start(args, fmt);
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrappedV(fmt, args);
            ImGui::PopStyleColor();
            va_end(args);
        }
    } // namespace

    namespace
    {
        using i18n::tr;

        // Экран настроек делаем заметно крупнее остальных экранов:
        // так поля и подписи легче читать и на них проще попадать мышью.
        constexpr float kOptionsScaleBoost = 1.35f;

        /// Единица ширины полей ввода/списков: для широкого моноширинного пиксельного
        /// шрифта даём дополнительный запас, чтобы длинные подписи не обрезались.
        float fieldWidthUnit()
        {
            return ImGui::GetFontSize() * (theme::isPixelFontActive() ? 1.6f : 1.f);
        }

        struct ResolutionPreset
        {
            const char *label;
            int width;
            int height;
        };

        const ResolutionPreset kResolutionPresets[] = {
            {"1280 x 720 (HD)", 1280, 720},
            {"1366 x 768", 1366, 768},
            {"1600 x 900", 1600, 900},
            {"1920 x 1080 (Full HD)", 1920, 1080},
            {"2560 x 1440 (QHD)", 2560, 1440},
            {"3840 x 2160 (4K UHD)", 3840, 2160},
        };

        constexpr int kResolutionPresetCount =
            static_cast<int>(sizeof(kResolutionPresets) / sizeof(kResolutionPresets[0]));

        int matchingResolutionPreset(int width, int height)
        {
            for (int i = 0; i < kResolutionPresetCount; ++i)
            {
                if (kResolutionPresets[i].width == width && kResolutionPresets[i].height == height)
                    return i;
            }
            return -1;
        }

        AppConfig::ScreenMode screenModeFromIndex(int index)
        {
            switch (index)
            {
            case 0:
                return AppConfig::ScreenMode::Windowed;
            case 1:
                return AppConfig::ScreenMode::Fullscreen;
            default:
                return AppConfig::ScreenMode::Borderless;
            }
        }

    } // namespace

    void OptionsState::onEnter()
    {
        AppConfig &config = context().config;
        m_screenMode = static_cast<int>(config.screenMode);
        m_width = static_cast<int>(config.width);
        m_height = static_cast<int>(config.height);

        m_autoUiScale = config.uiScale <= 0.f;
        m_uiScale = m_autoUiScale
                        ? automaticUiScale(context().window.getSize())
                        : std::clamp(config.uiScale, kUiMinScale, kUiMaxScale);
        m_scaleSliderDragging = false;
        m_scaleSliderWidth = 0.f;

        m_autosaveEnabled = config.autosaveEnabled;
        m_autosaveIntervalMinutes = std::clamp(config.autosaveIntervalMinutes,
                                               AppConfig::kMinAutosaveIntervalMinutes,
                                               AppConfig::kMaxAutosaveIntervalMinutes);

        m_russian = config.language == AppConfig::Language::Russian;

        m_status.clear();
        m_statusIsError = false;
        applyScale();
    }

    void OptionsState::onExit()
    {
        m_autosaveIntervalMinutes = std::clamp(m_autosaveIntervalMinutes,
                                               AppConfig::kMinAutosaveIntervalMinutes,
                                               AppConfig::kMaxAutosaveIntervalMinutes);
        context().config.autosaveEnabled = m_autosaveEnabled;
        context().config.autosaveIntervalMinutes = m_autosaveIntervalMinutes;

        // Настройки пишутся на диск только при выходе из этого экрана,
        // а не после каждого изменения ползунка или переключателя.
        saveSettings();
        applyUiScale(context().window.getSize(), context().config.uiScale);
    }

    void OptionsState::handleEvent(const sf::Event &event)
    {
        if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape)
            closeOptions();
    }

    void OptionsState::applyScale()
    {
        const sf::Vector2u windowSize = context().window.getSize();
        const float baseScale = context().config.uiScale > 0.f
                                    ? std::clamp(context().config.uiScale, kUiMinScale, kUiMaxScale)
                                    : automaticUiScale(windowSize);
        ImGui::GetIO().FontGlobalScale =
            std::clamp(baseScale * kOptionsScaleBoost, kUiMinScale, kUiMaxScale);
    }

    void OptionsState::setStatus(std::string text, bool error)
    {
        m_status = std::move(text);
        m_statusIsError = error;
    }

    void OptionsState::drawUi()
    {
        applyScale();

        const sf::Vector2u windowSize = context().window.getSize();
        ImGui::SetNextWindowPos(ImVec2(0.f, 0.f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(static_cast<float>(windowSize.x), static_cast<float>(windowSize.y)),
                                 ImGuiCond_Always);
        ImGui::Begin(i18n::trId("Options##options_screen").c_str(), nullptr,
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar);

        auto &res = context().resources;
        if (gui::texturedButton(res, "options_back", tr("< Back"), ImVec2(160.f, 0.f), icons::kArrowLeft))
            closeOptions();

        ImGui::Separator();

        ImGui::BeginChild("options_content", ImVec2(0.f, 0.f), false);
        drawDisplaySection();
        drawInterfaceSection();
        drawLanguageSection();
        drawAutosaveSection();

        ImGui::Separator();
        if (gui::texturedButton(res, "options_restore_defaults", tr("Restore defaults"), ImVec2(220.f, 0.f), icons::kWarning))
            restoreDefaults();

        if (!m_status.empty())
        {
            ImGui::Spacing();
            ImGui::TextColored(m_statusIsError ? ImVec4(0.95f, 0.4f, 0.35f, 1.f)
                                               : ImVec4(0.6f, 0.85f, 0.6f, 1.f),
                               "%s", tr(m_status.c_str()));
        }
        ImGui::EndChild();

        ImGui::End();
    }

    void OptionsState::drawDisplaySection()
    {
        ImGui::SeparatorText(tr("Display"));

        const char *screenModeNamesLocalized[] = {tr("Windowed"), tr("Fullscreen"), tr("Borderless")};
        const float unit = fieldWidthUnit();
        ImGui::SetNextItemWidth(unit * 14.f);
        ImGui::Combo(tr("Window mode"), &m_screenMode, screenModeNamesLocalized,
                     static_cast<int>(sizeof(screenModeNamesLocalized) / sizeof(screenModeNamesLocalized[0])));

        const bool windowed = m_screenMode == static_cast<int>(AppConfig::ScreenMode::Windowed);
        if (windowed)
        {
            const int preset = matchingResolutionPreset(m_width, m_height);
            const char *preview = preset >= 0 ? kResolutionPresets[preset].label : tr("Custom");

            ImGui::SetNextItemWidth(unit * 14.f);
            if (ImGui::BeginCombo(tr("Resolution preset"), preview))
            {
                for (int i = 0; i < kResolutionPresetCount; ++i)
                {
                    const bool selected = i == preset;
                    if (ImGui::Selectable(kResolutionPresets[i].label, selected))
                    {
                        m_width = kResolutionPresets[i].width;
                        m_height = kResolutionPresets[i].height;
                    }
                    if (selected)
                        ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }

            ImGui::SetNextItemWidth(unit * 6.f);
            if (ImGui::InputInt(tr("Width"), &m_width))
                m_width = std::clamp(m_width, 640, 7680);
            ImGui::SetNextItemWidth(unit * 6.f);
            if (ImGui::InputInt(tr("Height"), &m_height))
                m_height = std::clamp(m_height, 480, 4320);
        }
        else
        {
            const sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
            disabledWrapped("%s", (std::string(tr("Resolution: desktop")) + " (" +
                                       std::to_string(desktop.width) + " x " +
                                       std::to_string(desktop.height) + ").")
                                          .c_str());
        }

        disabledWrapped("%s", tr("Window mode and resolution are applied when you press the button below."));
        if (gui::texturedButton(context().resources, "options_apply_display", tr("Apply display settings"),
                                ImVec2(280.f, 0.f), icons::kCheck))
        {
            if (m_width < 640 || m_height < 480)
            {
                setStatus(tr("Resolution is too small: minimum is 640 x 480."), true);
            }
            else
            {
                AppConfig &config = context().config;
                const AppConfig::ScreenMode newMode = screenModeFromIndex(m_screenMode);
                const bool changed = config.screenMode != newMode ||
                                     config.width != static_cast<unsigned>(m_width) ||
                                     config.height != static_cast<unsigned>(m_height);
                config.screenMode = newMode;
                config.width = static_cast<unsigned>(m_width);
                config.height = static_cast<unsigned>(m_height);

                if (changed)
                    context().windowRecreateRequested = true;
                setStatus(changed ? tr("Display settings applied.")
                                  : tr("Display settings are up to date."),
                          false);
            }
        }
    }

    void OptionsState::drawInterfaceSection()
    {
        ImGui::SeparatorText(tr("Interface"));

        const sf::Vector2u windowSize = context().window.getSize();
        if (m_autoUiScale)
            m_uiScale = automaticUiScale(windowSize);

        bool autoScale = m_autoUiScale;
        if (ImGui::Checkbox(tr("Automatic UI scale (adapt to window size)"), &autoScale))
        {
            m_autoUiScale = autoScale;
            if (m_autoUiScale)
                context().config.uiScale = 0.f;
            else
            {
                m_uiScale = std::clamp(m_uiScale, kUiMinScale, kUiMaxScale);
                context().config.uiScale = m_uiScale;
            }
            applyScale();
        }

        if (m_autoUiScale)
        {
            m_scaleSliderDragging = false;
            disabledWrapped(tr("Current automatic scale: %.2fx (window height %u px)."),
                                automaticUiScale(windowSize), windowSize.y);
        }
        else
        {
            // Пока пользователь тянет ползунок, фиксируем его ширину: иначе пересчёт FontSize
            // сдвигает шкалу прямо под курсором и значение начинает дёргаться.
            const float targetWidth = fieldWidthUnit() * 14.f;
            if (!m_scaleSliderDragging || m_scaleSliderWidth <= 0.f)
                m_scaleSliderWidth = targetWidth;
            ImGui::SetNextItemWidth(m_scaleSliderWidth);
            float scale = m_uiScale;
            if (ImGui::SliderFloat(tr("UI scale"), &scale, kUiMinScale, kUiMaxScale, "%.2fx"))
            {
                m_uiScale = std::clamp(scale, kUiMinScale, kUiMaxScale);
                context().config.uiScale = m_uiScale;
                applyScale();
            }
            m_scaleSliderDragging = ImGui::IsItemActive();
            disabledWrapped("%s", tr("Manual scale overrides the automatic fit for all screens."));
        }
    }

    void OptionsState::drawLanguageSection()
    {
        ImGui::SeparatorText(tr("Language"));

        // Выпадающий список: названия языков показываются на самих языках.
        static const char *const kLanguageNames[] = {"English", "Русский"};
        const float unit = fieldWidthUnit();
        int languageIndex = m_russian ? 1 : 0;
        ImGui::SetNextItemWidth(unit * 14.f);
        if (ImGui::Combo(tr("Language"), &languageIndex, kLanguageNames, 2))
        {
            m_russian = languageIndex == 1;
            const AppConfig::Language newLanguage =
                m_russian ? AppConfig::Language::Russian : AppConfig::Language::English;
            context().config.language = newLanguage;
            i18n::setLanguage(newLanguage);
        }
        disabledWrapped("%s", tr("Interface language. Takes effect immediately."));

        // Выбор шрифта интерфейса: оба шрифта содержат кириллицу и латиницу.
        static const char *const kFontNames[] = {"Alegreya", "Press Start 2P"};
        int fontIndex = static_cast<int>(context().config.uiFont);
        ImGui::SetNextItemWidth(unit * 14.f);
        if (ImGui::Combo(tr("Font"), &fontIndex, kFontNames, 2))
        {
            context().config.uiFont = static_cast<AppConfig::UiFont>(fontIndex);
            theme::setActiveFont(context().config.uiFont);
            applyScale();
        }
        disabledWrapped("%s", tr("Interface font. Takes effect immediately."));
    }

    void OptionsState::drawAutosaveSection()
    {
        ImGui::SeparatorText(tr("Autosave"));

        if (ImGui::Checkbox(tr("Enable autosave"), &m_autosaveEnabled))
            context().config.autosaveEnabled = m_autosaveEnabled;

        if (m_autosaveEnabled)
        {
            ImGui::SetNextItemWidth(fieldWidthUnit() * 10.f);
            if (ImGui::InputInt(tr("Interval (minutes)"), &m_autosaveIntervalMinutes, 1, 5))
            {
                m_autosaveIntervalMinutes = std::clamp(m_autosaveIntervalMinutes,
                                                       0,
                                                       AppConfig::kMaxAutosaveIntervalMinutes);
                if (m_autosaveIntervalMinutes >= AppConfig::kMinAutosaveIntervalMinutes)
                    context().config.autosaveIntervalMinutes = m_autosaveIntervalMinutes;
            }
            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                m_autosaveIntervalMinutes = std::clamp(m_autosaveIntervalMinutes,
                                                       AppConfig::kMinAutosaveIntervalMinutes,
                                                       AppConfig::kMaxAutosaveIntervalMinutes);
                context().config.autosaveIntervalMinutes = m_autosaveIntervalMinutes;
            }

            const int shown = std::clamp(m_autosaveIntervalMinutes,
                                         AppConfig::kMinAutosaveIntervalMinutes,
                                         AppConfig::kMaxAutosaveIntervalMinutes);
            const int hours = shown / 60;
            const int mins = shown % 60;
            if (hours > 0 && mins > 0)
                disabledWrapped(tr("Saves open changes every %d h %d min (min %d min)."),
                                    hours, mins, AppConfig::kMinAutosaveIntervalMinutes);
            else if (hours > 0)
                disabledWrapped(tr("Saves open changes every %d h (min %d min)."),
                                    hours, AppConfig::kMinAutosaveIntervalMinutes);
            else
                disabledWrapped(tr("Saves open changes every %d min (min %d min)."),
                                    mins, AppConfig::kMinAutosaveIntervalMinutes);
            disabledWrapped("%s", tr("Updates the active file, or autosave_* in the saves folder if not saved yet."));
        }
        else
        {
            disabledWrapped("%s", tr("Disabled. Turn on to automatically save scenarios, parties, and sessions."));
        }
    }

    void OptionsState::saveSettings()
    {
        std::string error;
        const std::filesystem::path path = SettingsSerializer::defaultPath();
        if (SettingsSerializer::save(context().config, path, &error))
            setStatus(std::string(tr("Saved")) + ": " + path.string(), false);
        else
            setStatus(std::string(tr("Save failed")) + ": " + error, true);
    }

    void OptionsState::restoreDefaults()
    {
        const AppConfig defaults;
        m_screenMode = static_cast<int>(defaults.screenMode);
        m_width = static_cast<int>(defaults.width);
        m_height = static_cast<int>(defaults.height);

        m_autoUiScale = true;
        m_uiScale = automaticUiScale(context().window.getSize());
        m_scaleSliderDragging = false;
        m_scaleSliderWidth = 0.f;

        m_autosaveEnabled = defaults.autosaveEnabled;
        m_autosaveIntervalMinutes = defaults.autosaveIntervalMinutes;

        AppConfig &config = context().config;
        config.uiScale = 0.f;
        config.autosaveEnabled = defaults.autosaveEnabled;
        config.autosaveIntervalMinutes = defaults.autosaveIntervalMinutes;
        config.campaignDir.clear();
        config.saveDir.clear();
        applyScale();

        config.uiFont = defaults.uiFont;
        theme::setActiveFont(config.uiFont);
        applyScale();

        m_russian = false;
        context().config.language = AppConfig::Language::English;
        i18n::setLanguage(AppConfig::Language::English);

        setStatus(tr("Defaults restored"), false);
    }

    void OptionsState::closeOptions()
    {
        context().states.requestPop();
    }

} // namespace dnd::core
