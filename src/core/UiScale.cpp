#include "core/UiScale.hpp"

#include <imgui.h>

#include <algorithm>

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

    float applyUiScale(const sf::Vector2u &windowSize, float overrideScale)
    {
        const float scale = overrideScale > 0.f
                                ? std::clamp(overrideScale, kUiMinScale, kUiMaxScale)
                                : automaticUiScale(windowSize);
        ImGui::GetIO().FontGlobalScale = scale;
        return scale;
    }

} // namespace dnd::core
