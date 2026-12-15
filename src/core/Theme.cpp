#include "core/Theme.hpp"

#include <imgui.h>

#include <filesystem>

namespace dnd::core::theme
{

    void applyStyle()
    {
        ImGuiStyle &style = ImGui::GetStyle();

        // Форма: более округлые, "вырезанные" элементы вместо прямоугольных ImGui по умолчанию.
        style.WindowRounding = 8.f;
        style.ChildRounding = 8.f;
        style.FrameRounding = 6.f;
        style.PopupRounding = 8.f;
        style.ScrollbarRounding = 8.f;
        style.GrabRounding = 6.f;
        style.TabRounding = 6.f;
        style.WindowBorderSize = 1.f;
        style.FrameBorderSize = 1.f;
        style.PopupBorderSize = 1.f;

        // Больше воздуха вокруг текста и между виджетами - крупнее и приятнее тыкать мышью.
        style.WindowPadding = ImVec2(14.f, 14.f);
        style.FramePadding = ImVec2(10.f, 6.f);
        style.ItemSpacing = ImVec2(10.f, 8.f);
        style.ItemInnerSpacing = ImVec2(8.f, 6.f);
        style.IndentSpacing = 20.f;

        // Палитра "Emberhold": тёмный пергамент/готика + золотой акцент.
        // panel body #241E2E .. #17131D, gold trim #B8893C, light trim #E6C079, parchment #E8DCC0.
        const ImVec4 panelDark(0x17 / 255.f, 0x13 / 255.f, 0x1D / 255.f, 1.00f);
        const ImVec4 panelBody(0x24 / 255.f, 0x1E / 255.f, 0x2E / 255.f, 0.97f);
        const ImVec4 panelLight(0x2E / 255.f, 0x27 / 255.f, 0x3A / 255.f, 1.00f);
        const ImVec4 gold(0xB8 / 255.f, 0x89 / 255.f, 0x3C / 255.f, 1.00f);
        const ImVec4 goldLight(0xE6 / 255.f, 0xC0 / 255.f, 0x79 / 255.f, 1.00f);
        const ImVec4 parchment(0xE8 / 255.f, 0xDC / 255.f, 0xC0 / 255.f, 1.00f);
        const ImVec4 parchmentDim(0xE8 / 255.f, 0xDC / 255.f, 0xC0 / 255.f, 0.60f);

        ImVec4 *colors = style.Colors;
        colors[ImGuiCol_Text] = parchment;
        colors[ImGuiCol_TextDisabled] = parchmentDim;
        colors[ImGuiCol_WindowBg] = panelDark;
        colors[ImGuiCol_ChildBg] = ImVec4(panelBody.x, panelBody.y, panelBody.z, 0.55f);
        colors[ImGuiCol_PopupBg] = panelBody;
        colors[ImGuiCol_Border] = gold;
        colors[ImGuiCol_BorderShadow] = ImVec4(0.f, 0.f, 0.f, 0.f);
        colors[ImGuiCol_FrameBg] = panelBody;
        colors[ImGuiCol_FrameBgHovered] = panelLight;
        colors[ImGuiCol_FrameBgActive] = panelLight;
        colors[ImGuiCol_TitleBg] = panelDark;
        colors[ImGuiCol_TitleBgActive] = panelBody;
        colors[ImGuiCol_TitleBgCollapsed] = panelDark;
        colors[ImGuiCol_MenuBarBg] = panelBody;
        colors[ImGuiCol_ScrollbarBg] = panelDark;
        colors[ImGuiCol_ScrollbarGrab] = gold;
        colors[ImGuiCol_ScrollbarGrabHovered] = goldLight;
        colors[ImGuiCol_ScrollbarGrabActive] = goldLight;
        colors[ImGuiCol_CheckMark] = goldLight;
        colors[ImGuiCol_SliderGrab] = gold;
        colors[ImGuiCol_SliderGrabActive] = goldLight;
        colors[ImGuiCol_Button] = panelLight;
        colors[ImGuiCol_ButtonHovered] = gold;
        colors[ImGuiCol_ButtonActive] = goldLight;
        colors[ImGuiCol_Header] = ImVec4(gold.x, gold.y, gold.z, 0.45f);
        colors[ImGuiCol_HeaderHovered] = ImVec4(gold.x, gold.y, gold.z, 0.75f);
        colors[ImGuiCol_HeaderActive] = gold;
        colors[ImGuiCol_Separator] = ImVec4(gold.x, gold.y, gold.z, 0.5f);
        colors[ImGuiCol_SeparatorHovered] = goldLight;
        colors[ImGuiCol_SeparatorActive] = goldLight;
        colors[ImGuiCol_ResizeGrip] = ImVec4(gold.x, gold.y, gold.z, 0.3f);
        colors[ImGuiCol_ResizeGripHovered] = gold;
        colors[ImGuiCol_ResizeGripActive] = goldLight;
        colors[ImGuiCol_Tab] = panelBody;
        colors[ImGuiCol_TabHovered] = gold;
        colors[ImGuiCol_TabActive] = ImVec4(gold.x, gold.y, gold.z, 0.7f);
        colors[ImGuiCol_TabUnfocused] = panelDark;
        colors[ImGuiCol_TabUnfocusedActive] = panelBody;
        colors[ImGuiCol_PlotHistogram] = gold;
        colors[ImGuiCol_PlotHistogramHovered] = goldLight;
        colors[ImGuiCol_TextSelectedBg] = ImVec4(gold.x, gold.y, gold.z, 0.4f);
        colors[ImGuiCol_NavHighlight] = goldLight;
    }

    namespace
    {
        constexpr int kFontCount = 2;
        ImFont *g_fonts[kFontCount] = {nullptr, nullptr};
        ImFont *g_active = nullptr;

        // Родной размер сетки Press Start 2P (8x8 px). При таком размере в атласе
        // нет полупрозрачного сглаживания, а GL_NEAREST сохраняет чёткие пиксельные края.
        constexpr float kPixelFontNativeSize = 8.f;
        // По высоте строчных и прописных букв Press Start 2P в ~1.88 раза крупнее Alegreya (20 px).
        // Базовый Scale = 4/3 (10.67 px) выравнивает визуальный размер шрифтов и при типовых
        // значениях ползунка даёт точные кратные сетки (0.75x -> 8 px, 1.5x -> 16 px, 3.0x -> 32 px).
        constexpr float kPixelFontBaseScale = 4.f / 3.f;
        constexpr float kPixelFontCanvasScale = 2.f / 3.f;

        ImFont *loadFont(const std::filesystem::path &path, float size, int oversample, bool pixelSnap = false)
        {
            std::error_code ec;
            if (!std::filesystem::exists(path, ec))
                return nullptr;

            ImGuiIO &io = ImGui::GetIO();
            ImFontConfig config;
            config.OversampleH = oversample;
            config.OversampleV = oversample;
            config.PixelSnapH = pixelSnap;
            // Кириллица + латиница + базовая пунктуация одним шрифтом - для переключателя языка.
            return io.Fonts->AddFontFromFileTTF(path.string().c_str(), size, &config,
                                                io.Fonts->GetGlyphRangesCyrillic());
        }
    } // namespace

    bool loadFonts(const std::string &assetRoot, AppConfig::UiFont active)
    {
        ImGuiIO &io = ImGui::GetIO();
        io.Fonts->Clear();
        g_fonts[0] = g_fonts[1] = nullptr;
        g_active = nullptr;

        const std::filesystem::path fontsDir = std::filesystem::u8path(assetRoot) / "fonts";
        g_fonts[static_cast<int>(AppConfig::UiFont::Alegreya)] =
            loadFont(fontsDir / "Alegreya.ttf", 20.f, 3);
        // Пиксельный шрифт: грузим в родной сетке 8 px без oversampling и приводим Scale к Alegreya,
        // чтобы UI scale ползунок одинаково и плавно управлял размером обоих шрифтов.
        ImFont *pixelFont = loadFont(fontsDir / "PressStart2P-Regular.ttf", kPixelFontNativeSize, 1, /*pixelSnap=*/true);
        if (pixelFont != nullptr)
            pixelFont->Scale = kPixelFontBaseScale;
        g_fonts[static_cast<int>(AppConfig::UiFont::PressStart2P)] = pixelFont;

        if (g_fonts[0] == nullptr && g_fonts[1] == nullptr)
            return false; // ImGui::SFML::UpdateFontTexture() соберёт атлас со встроенным шрифтом

        setActiveFont(active);
        return true;
    }

    void setActiveFont(AppConfig::UiFont font)
    {
        ImFont *chosen = g_fonts[static_cast<int>(font)];
        if (chosen == nullptr)
        {
            for (ImFont *candidate : g_fonts)
                if (candidate != nullptr)
                {
                    chosen = candidate;
                    break;
                }
        }
        if (chosen != nullptr)
        {
            ImGui::GetIO().FontDefault = chosen;
            g_active = chosen;
        }
    }

    bool isPixelFontActive()
    {
        return g_active != nullptr && g_active == g_fonts[static_cast<int>(AppConfig::UiFont::PressStart2P)];
    }

    float canvasFontScale()
    {
        return isPixelFontActive() ? kPixelFontCanvasScale : 1.f;
    }

} // namespace dnd::core::theme
