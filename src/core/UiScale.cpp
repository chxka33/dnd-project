#include "core/UiScale.hpp"

#include "core/Theme.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace dnd::core
{

    float automaticUiScale(const sf::Vector2u &windowSize)
    {
        if (windowSize.x == 0 || windowSize.y == 0)
            return kUiReferenceScale;

        // Берём меньшее из отношений: и узкое, и низкое окно уменьшает интерфейс.
        const float relativeHeight = static_cast<float>(windowSize.y) / kUiReferenceHeight;
        const float relativeWidth = static_cast<float>(windowSize.x) / kUiReferenceWidth;
        return std::clamp(kUiReferenceScale * std::min(relativeHeight, relativeWidth),
                          kUiMinScale, kUiMaxScale);
    }

    float snapFontScale(float scale)
    {
        if (!theme::isPixelFontActive())
            return scale;
        return std::max(1.f, std::round(scale * 2.f) / 2.f);
    }

    float applyUiScale(const sf::Vector2u &windowSize, float overrideScale)
    {
        const float scale = overrideScale > 0.f ? overrideScale : automaticUiScale(windowSize);
        const float applied = snapFontScale(scale);
        ImGui::GetIO().FontGlobalScale = applied;
        return applied;
    }

} // namespace dnd::core
