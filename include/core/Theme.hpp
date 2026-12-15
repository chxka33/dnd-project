#pragma once

#include "core/AppConfig.hpp"

#include <string>

namespace dnd::core::theme
{

    /// Тёмная "dark fantasy" палитра (готика + золото), скругления и отступы.
    /// Настройки ImGuiStyle глобальные, поэтому вызывать один раз после КАЖДОГО
    /// ImGui::SFML::Init (т.е. и при старте, и после пересоздания окна).
    void applyStyle();

    /// Грузит основной шрифт (кириллица + латиница) и собирает атлас ImGui.
    /// assetRoot - корень каталога assets (AppConfig::assetRoot, уже абсолютный).
    /// Вызывать после ImGui::SFML::Init(window, /*loadDefaultFont=*/false) и
    /// завершать вызовом ImGui::SFML::UpdateFontTexture() сразу после этой функции.
    /// Возвращает false, если шрифт не нашёлся - тогда остаётся встроенный шрифт ImGui.
    bool loadFonts(const std::string &assetRoot, AppConfig::UiFont active = AppConfig::UiFont::Alegreya);

    /// Переключает активный шрифт интерфейса (применяется со следующего кадра).
    /// Если нужный шрифт не загружен, остаётся текущий.
    void setActiveFont(AppConfig::UiFont font);

    /// true, если сейчас активен пиксельный шрифт (Press Start 2P).
    bool isPixelFontActive();

    /// Множитель для мест с явным размером шрифта в пикселях (например, подписи на холсте
    /// редактора), чтобы широкий пиксельный шрифт не выходил за границы узлов.
    float canvasFontScale();

} // namespace dnd::core::theme
