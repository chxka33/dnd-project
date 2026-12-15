#include "core/Application.hpp"
#include "core/CharactersState.hpp"
#include "core/EditorState.hpp"
#include "core/SimulatorState.hpp"
#include "core/Localization.hpp"
#include "core/MainMenuState.hpp"
#include "core/OptionsState.hpp"
#include "core/SettingsSerializer.hpp"
#include "core/SimulatorState.hpp"
#include "core/Theme.hpp"
#include "core/UiScale.hpp"
#include "utils/ExecutablePath.hpp"
#include "utils/FileDialog.hpp"

#include <SFML/Graphics/Image.hpp>
#include <SFML/System/Clock.hpp>

#include <imgui-SFML.h>
#include <imgui.h>

#include <filesystem>
#include <memory>
#include <stdexcept> // для std::runtime_error

namespace dnd::core
{

    namespace
    {
        AppConfig loadConfiguration(const AppConfig &defaults)
        {
            AppConfig config = defaults;
            std::string error;
            if (!SettingsSerializer::load(config, SettingsSerializer::defaultPath(), &error))
            {
                // Отсутствие файла — нормальная ситуация первого запуска.
                // Повреждённый файл просто игнорируем и стартуем со значений по умолчанию.
            }
            return config;
        }
    } // namespace

    Application::Application(const AppConfig &config)
        : m_config(loadConfiguration(config)), m_window([&]
                                                        {
        if (m_config.screenMode == AppConfig::ScreenMode::Fullscreen)
        {
            // Эксклюзивный fullscreen, меняет разрешение монитора
            return sf::RenderWindow(sf::VideoMode::getDesktopMode(),
                                    m_config.title,
                                    sf::Style::Fullscreen);
        }

        if (m_config.screenMode == AppConfig::ScreenMode::Borderless)
        {
            // Окно без рамки во весь экран — лучший вариант на практике
            return sf::RenderWindow(sf::VideoMode::getDesktopMode(),
                                    m_config.title,
                                    sf::Style::None);
        }

        return sf::RenderWindow(sf::VideoMode(m_config.width, m_config.height),
                                m_config.title); }()),
          m_context{m_window, m_resources, m_states, m_roster, m_config}
    {
        m_window.setFramerateLimit(m_config.fps);
        {
            std::filesystem::path root = std::filesystem::u8path(m_config.assetRoot);
            if (root.is_relative())
                root = utils::resourceDir() / root;
            m_resources.setAssetRoot(root.string());
        }
        m_hasDefaultCursor = m_defaultCursor.loadFromSystem(sf::Cursor::Arrow);

        applyWindowIcon();
        i18n::setLanguage(m_config.language);

        // loadDefaultFont=false: свой шрифт (с кириллицей) грузится в setupImGuiAppearance().
        // Отключаем imgui.ini — позже его можно вернуть для запоминания раскладки окон.
        if (!ImGui::SFML::Init(m_window, false))
        {
            throw std::runtime_error("Failed to initialise ImGui-SFML");
        }
        ImGui::GetIO().IniFilename = nullptr;
        setupImGuiAppearance();

        m_states.setContext(&m_context);
        utils::setDialogWindow(&m_window, m_config.screenMode == AppConfig::ScreenMode::Fullscreen);
        registerStates();
        m_states.requestSwitch(StateId::MainMenu);
        m_states.applyPending();
    }

    Application::~Application()
    {
        utils::setDialogWindow(nullptr, false);
        if (m_hasDefaultCursor && m_window.isOpen())
            m_window.setMouseCursor(m_defaultCursor);
        ImGui::SFML::Shutdown();
    }

    void Application::registerStates()
    {
        m_states.registerState(StateId::MainMenu,
                               []
                               { return std::make_unique<MainMenuState>(); });
        m_states.registerState(StateId::Editor,
                               []
                               { return std::make_unique<EditorState>(); });
        m_states.registerState(StateId::Simulator,
                               []
                               { return std::make_unique<SimulatorState>(); });
        m_states.registerState(StateId::Characters,
                               []
                               { return std::make_unique<CharactersState>(); });
        m_states.registerState(StateId::Options,
                               []
                               { return std::make_unique<OptionsState>(); });
        // Масштаб интерфейса задаётся в AppConfig::uiScale: 0 — авто по размеру окна,
        // любое значение > 0 — ручной масштаб из экрана Options.
    }

    void Application::setupImGuiAppearance()
    {
        theme::applyStyle();
        theme::loadFonts(m_resources.assetRoot(), m_config.uiFont);
        if (!ImGui::SFML::UpdateFontTexture())
            throw std::runtime_error("Failed to upload ImGui font atlas");
        applyUiScale(m_window.getSize(), m_config.uiScale);
    }

    void Application::applyWindowIcon()
    {
        std::filesystem::path root = std::filesystem::u8path(m_config.assetRoot);
        if (root.is_relative())
            root = utils::resourceDir() / root;
        const std::filesystem::path iconPath = root / "textures" / "app_icon.png";

        sf::Image icon;
        if (icon.loadFromFile(iconPath.string()))
            m_window.setIcon(icon.getSize().x, icon.getSize().y, icon.getPixelsPtr());
        // Если файла нет - окно остаётся с иконкой по умолчанию, без ошибки.
    }

    void Application::recreateWindow()
    {
        // На X11 ImGui::SFML хранит собственные X11-курсоры; перед их освобождением
        // переключаем окно на долговечный системный курсор, иначе cleanup() у старого окна
        // вызовет XDefineCursor с уже удалённым Cursor ID (BadCursor).
        if (m_hasDefaultCursor && m_window.isOpen())
            m_window.setMouseCursor(m_defaultCursor);
        ImGui::SFML::Shutdown();

        sf::VideoMode mode;
        sf::Uint32 style = sf::Style::Default;
        switch (m_config.screenMode)
        {
        case AppConfig::ScreenMode::Fullscreen:
            mode = sf::VideoMode::getDesktopMode();
            style = sf::Style::Fullscreen;
            break;
        case AppConfig::ScreenMode::Borderless:
            mode = sf::VideoMode::getDesktopMode();
            style = sf::Style::None;
            break;
        case AppConfig::ScreenMode::Windowed:
        default:
            mode = sf::VideoMode(m_config.width, m_config.height);
            style = sf::Style::Default;
            break;
        }

        m_window.create(mode, m_config.title, style);
        m_window.setFramerateLimit(m_config.fps);
        applyWindowIcon();

        if (!ImGui::SFML::Init(m_window, false))
            throw std::runtime_error("Failed to re-initialise ImGui-SFML after window change");
        ImGui::GetIO().IniFilename = nullptr;
        setupImGuiAppearance();
        utils::setDialogWindow(&m_window, m_config.screenMode == AppConfig::ScreenMode::Fullscreen);
    }

    void Application::processEvents()
    {
        sf::Event event;
        while (m_window.pollEvent(event))
        {
            ImGui::SFML::ProcessEvent(m_window, event);

            if (event.type == sf::Event::Closed)
            {
                m_window.close();
                return;
            }

            // Не пускаем в игру ввод, который «съел» ImGui.
            const ImGuiIO &io = ImGui::GetIO();
            const bool mouse = event.type == sf::Event::MouseButtonPressed || event.type == sf::Event::MouseButtonReleased || event.type == sf::Event::MouseMoved || event.type == sf::Event::MouseWheelScrolled;
            const bool keyboard = event.type == sf::Event::KeyPressed || event.type == sf::Event::KeyReleased || event.type == sf::Event::TextEntered;
            if ((mouse && io.WantCaptureMouse) || (keyboard && io.WantCaptureKeyboard))
            {
                continue;
            }
            m_states.handleEvent(event);
        }
    }

    int Application::run()
    {
        // Логика обновляется с фиксированным шагом, отрисовка — на каждый кадр.
        const sf::Time step = sf::seconds(1.f / 60.f);
        const sf::Time maxFrame = sf::seconds(0.25f); // защита от «спирали смерти»

        sf::Clock clock;
        sf::Time accumulator = sf::Time::Zero;

        while (m_window.isOpen() && !m_states.empty())
        {
            sf::Time frame = clock.restart();
            if (frame > maxFrame)
                frame = maxFrame;
            accumulator += frame;

            processEvents();

            while (accumulator >= step)
            {
                m_states.update(step);
                accumulator -= step;
            }

            ImGui::SFML::Update(m_window, frame);
            m_states.drawUi();

            m_window.clear(sf::Color(24, 20, 18));
            m_states.render(m_window);
            ImGui::SFML::Render(m_window);
            m_window.display();

            m_states.applyPending(); // смена экранов — только между кадрами

            if (m_context.windowRecreateRequested)
            {
                m_context.windowRecreateRequested = false;
                recreateWindow();
            }
        }
        return 0;
    }

} // namespace dnd::core