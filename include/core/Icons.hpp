#pragma once

// Пути к текстурам (относительно AppConfig::assetRoot), загружаемым через
// ResourceManager::texture(). Иконки - из набора Emberhold Free (parchment, 64px).
namespace dnd::core::icons
{
    inline constexpr const char *kScroll = "textures/icons/scroll.png";       // Scenario Editor
    inline constexpr const char *kPlay = "textures/icons/play.png";          // Game Simulator / Start
    inline constexpr const char *kShield = "textures/icons/shield.png";       // Characters
    inline constexpr const char *kSettings = "textures/icons/settings.png";  // Options
    inline constexpr const char *kClose = "textures/icons/close.png";        // Quit / Cancel / X
    inline constexpr const char *kArrowLeft = "textures/icons/arrow_left.png"; // Back
    inline constexpr const char *kCheck = "textures/icons/check.png";        // Confirm / Apply
    inline constexpr const char *kPlus = "textures/icons/plus.png";          // +HP / Add
    inline constexpr const char *kMinus = "textures/icons/minus.png";        // -HP
    inline constexpr const char *kTrash = "textures/icons/trash.png";        // Remove
    inline constexpr const char *kCoin = "textures/icons/coin.png";          // Loot
    inline constexpr const char *kBag = "textures/icons/bag.png";            // Inventory / Sheet
    inline constexpr const char *kLightning = "textures/icons/lightning.png"; // Roll / Resolve
    inline constexpr const char *kStar = "textures/icons/star.png";          // Start combat
    inline constexpr const char *kInfo = "textures/icons/info.png";          // Info
    inline constexpr const char *kWarning = "textures/icons/warning.png";    // Reset / warnings
    inline constexpr const char *kHeart = "textures/icons/heart.png";        // HP related

    // Фон кнопок (9-slice, 160x56, inset 18) и фон иконок-кнопок (56x56, не резать).
    inline constexpr const char *kBtnStandardNormal = "textures/ui/btn_standard_normal.png";
    inline constexpr const char *kBtnStandardHover = "textures/ui/btn_standard_hover.png";
    inline constexpr const char *kBtnStandardPressed = "textures/ui/btn_standard_pressed.png";
    inline constexpr const char *kBtnIconNormal = "textures/ui/btn_icon_normal.png";
    inline constexpr const char *kBtnIconHover = "textures/ui/btn_icon_hover.png";
    inline constexpr const char *kBtnIconPressed = "textures/ui/btn_icon_pressed.png";
    inline constexpr const char *kToggleOn = "textures/ui/toggle_on.png";
    inline constexpr const char *kToggleOff = "textures/ui/toggle_off.png";
    inline constexpr const char *kPanelOrnate = "textures/ui/panel_ornate.png";

    inline constexpr float kBtnStandardInset = 18.f;
    inline constexpr float kBtnStandardNativeW = 160.f;
    inline constexpr float kBtnStandardNativeH = 56.f;
    inline constexpr float kPanelOrnateInset = 26.f;
    inline constexpr float kPanelOrnateNative = 128.f;
} // namespace dnd::core::icons
