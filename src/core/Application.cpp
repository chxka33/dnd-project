#include "core/Application.hpp"
#include "core/CharactersState.hpp"
#include "core/EditorState.hpp"
#include "core/SimulatorState.hpp"
#include "core/MainMenuState.hpp"
#include "core/OptionsState.hpp"
#include "core/SettingsSerializer.hpp"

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

        /// Основной шрифт интерфейса — пиксельный Press Start 2P (лицензия OFL, см. assets/fonts).
        /// Рисуется в базовых 8 px (родная сетка шрифта); итоговый размер задаёт
        /// FontGlobalScale из UiScale, поэтому интерфейс масштабируется как раньше.
        constexpr const char *kMainFontFile = "fonts/PressStart2P-Regular.ttf";
        constexpr float kMainFontSize = 8.f;

        /// Инициализирует ImGui-SFML и подключает основной шрифт.
        /// Если файла шрифта нет — молча остаёмся на встроенном шрифте ImGui.
        /// Вызывать после каждого создания окна: Shutdown() уничтожает атлас шрифтов.
        bool initImGui(sf::RenderWindow &window, const std::string &assetRoot)
        {
            // false — не подгружать встроенный шрифт автоматически, мы подключим свой.
            if (!ImGui::SFML::Init(window, false))
                return false;

            ImGuiIO &io = ImGui::GetIO();
            io.IniFilename = nullptr;

            // Латиница + кириллица (в интерфейсе есть русский текст) + типографика.
            // Диапазоны должны жить дольше атласа, поэтому static.
            static ImVector<ImWchar> ranges;
            if (ranges.empty())
            {
                ImFontGlyphRangesBuilder builder;
                builder.AddRanges(io.Fonts->GetGlyphRangesCyrillic()); // ASCII, Latin-1 («», ×) и кириллица
                static const ImWchar extra[] = {0x2010, 0x2027, // тире, кавычки, многоточие
                                                0x2190, 0x2193, // стрелки
                                                0};
                builder.AddRanges(extra);
                builder.BuildRanges(&ranges);
            }

            const std::string fontPath = (std::filesystem::path(assetRoot) / kMainFontFile).string();

            ImFontConfig cfg;
            cfg.OversampleH = cfg.OversampleV = 1; // пиксельный шрифт: без сглаживания
            cfg.PixelSnapH = true;
            ImFont *font = std::filesystem::exists(fontPath)
                               ? io.Fonts->AddFontFromFileTTF(fontPath.c_str(), kMainFontSize, &cfg, ranges.Data)
                               : nullptr;
            if (font == nullptr)
                io.Fonts->AddFontDefault(); // запасной вариант, чтобы приложение запустилось

            return ImGui::SFML::UpdateFontTexture();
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
        m_resources.setAssetRoot(m_config.assetRoot);

        // imgui.ini отключён (внутри initImGui) — позже его можно вернуть для запоминания раскладки окон.
        if (!initImGui(m_window, m_config.assetRoot))
        {
            throw std::runtime_error("Failed to initialise ImGui-SFML");
        }

        m_states.setContext(&m_context);
        registerStates();
        m_states.requestSwitch(StateId::MainMenu);
        m_states.applyPending();
    }

    Application::~Application()
    {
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

    void Application::recreateWindow()
    {
        // При смене режима/разрешения SFML уничтожает старый OpenGL-контекст,
        // поэтому ImGui-SFML нужно инициализировать заново уже после создания окна.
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

        if (!initImGui(m_window, m_config.assetRoot))
            throw std::runtime_error("Failed to re-initialise ImGui-SFML after window change");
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