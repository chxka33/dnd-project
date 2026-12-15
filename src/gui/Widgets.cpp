#include "gui/Widgets.hpp"

#include "core/Icons.hpp"
#include "core/Localization.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace dnd::gui
{

    namespace
    {
        using dnd::core::i18n::tr;

        // Тот же трюк, что использует imgui-SFML внутри себя для sf::Texture -> ImTextureID:
        // хэндл OpenGL-текстуры копируется в указатель-идентификатор ImGui "как есть".
        ImTextureID toImTextureID(const sf::Texture &texture)
        {
            ImTextureID id = static_cast<ImTextureID>(nullptr);
            const unsigned int handle = texture.getNativeHandle();
            std::memcpy(&id, &handle, sizeof(handle));
            return id;
        }

        // Рисует текстуру растянутой на 9 сегментов: углы (inset x inset) сохраняют исходный
        // размер, края и середина растягиваются. Подходит для фонов кнопок произвольного размера.
        void draw9Slice(ImDrawList *drawList, ImTextureID texture, const ImVec2 &textureSize,
                        float inset, const ImVec2 &pos, const ImVec2 &size)
        {
            const float insetX = std::min(inset, size.x * 0.5f);
            const float insetY = std::min(inset, size.y * 0.5f);
            const float xs[4] = {pos.x, pos.x + insetX, pos.x + size.x - insetX, pos.x + size.x};
            const float ys[4] = {pos.y, pos.y + insetY, pos.y + size.y - insetY, pos.y + size.y};
            const float us[4] = {0.f, inset / textureSize.x, 1.f - inset / textureSize.x, 1.f};
            const float vs[4] = {0.f, inset / textureSize.y, 1.f - inset / textureSize.y, 1.f};

            for (int row = 0; row < 3; ++row)
            {
                for (int col = 0; col < 3; ++col)
                {
                    drawList->AddImage(texture, ImVec2(xs[col], ys[row]), ImVec2(xs[col + 1], ys[row + 1]),
                                       ImVec2(us[col], vs[row]), ImVec2(us[col + 1], vs[row + 1]));
                }
            }
        }

        constexpr float kButtonPadX = 18.f;   // отступ от края кнопки до содержимого (= inset 9-slice)
        constexpr float kButtonIconGap = 8.f; // зазор между иконкой и текстом

        // Размер шрифта, при котором текст (с иконкой) помещается в maxW x maxH.
        float fittedButtonFontSize(ImFont *font, float fontSize, const char *label, bool hasIcon,
                                   float maxW, float maxH)
        {
            if (maxW < FLT_MAX)
            {
                const float textW = font->CalcTextSizeA(fontSize, FLT_MAX, 0.f, label).x;
                const float iconW = hasIcon ? fontSize * 1.1f + kButtonIconGap : 0.f;
                const float avail = maxW - kButtonPadX * 2.f;
                if (textW + iconW > avail && avail > 0.f)
                {
                    // Ширина текста и иконки линейна по размеру шрифта; зазор постоянный.
                    const float perUnit = (textW + (hasIcon ? fontSize * 1.1f : 0.f)) / fontSize;
                    const float room = avail - (hasIcon ? kButtonIconGap : 0.f);
                    fontSize = std::max(6.f, room / perUnit);
                }
            }
            if (maxH < FLT_MAX)
                fontSize = std::min(fontSize, maxH * 0.55f);
            return fontSize;
        }

        // Пытается получить текстуру, не роняя приложение, если файл не нашёлся на диске -
        // в этом случае вызывающий код рисует обычную заливку ImGui вместо текстуры.
        const sf::Texture *tryTexture(core::ResourceManager &res, const char *path)
        {
            if (path == nullptr)
                return nullptr;
            try
            {
                return &res.texture(path);
            }
            catch (const std::exception &)
            {
                return nullptr;
            }
        }
    } // namespace

    float buttonFitScale(const char *label, bool hasIcon, const ImVec2 &size, float fontScale)
    {
        ImFont *font = ImGui::GetFont();
        const float base = ImGui::GetFontSize();
        const float fitted = fittedButtonFontSize(font, base * fontScale, label, hasIcon,
                                                  size.x > 0.f ? size.x : FLT_MAX,
                                                  size.y > 0.f ? size.y : FLT_MAX);
        return fitted / base;
    }

    bool texturedButton(core::ResourceManager &res, const char *strId, const char *label,
                        ImVec2 size, const char *iconPath, float fontScale)
    {
        using namespace core::icons;

        ImFont *font = ImGui::GetFont();
        float fontSize = ImGui::GetFontSize() * fontScale;
        const bool fillWidth = size.x < 0.f;
        const bool fixedHeight = size.y > 0.f;

        // size.x < 0 - растянуть на всю доступную ширину (одинаковые кнопки), текст при
        // необходимости уменьшается. size.x > 0 - минимальная ширина: если текст крупнее,
        // кнопка расширяется. size.x == 0 - подогнать по тексту.
        if (fillWidth)
            size.x = ImGui::GetContentRegionAvail().x + size.x + 1.f;
        const float availW = fillWidth ? size.x : FLT_MAX;
        const float availH = fixedHeight ? size.y : FLT_MAX;
        fontSize = fittedButtonFontSize(font, fontSize, label, iconPath != nullptr, availW, availH);

        const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.f, label);
        const float iconDim = fontSize * 1.1f;
        if (!fillWidth)
        {
            const float needed = textSize.x + kButtonPadX * 2.f + (iconPath ? iconDim + kButtonIconGap : 0.f);
            size.x = std::max(size.x, needed);
        }
        if (!fixedHeight)
            size.y = fontSize + ImGui::GetStyle().FramePadding.y * 2.f + 8.f;

        ImGui::PushID(strId);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const bool pressed = ImGui::InvisibleButton("##texturedButton", size);
        const bool hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();

        const char *bgPath = active ? kBtnStandardPressed : (hovered ? kBtnStandardHover : kBtnStandardNormal);
        const sf::Texture *bg = tryTexture(res, bgPath);

        ImDrawList *drawList = ImGui::GetWindowDrawList();
        if (bg != nullptr)
        {
            draw9Slice(drawList, toImTextureID(*bg), ImVec2(kBtnStandardNativeW, kBtnStandardNativeH),
                      kBtnStandardInset, pos, size);
        }
        else
        {
            const ImU32 fill = ImGui::GetColorU32(active ? ImGuiCol_ButtonActive
                                                          : (hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button));
            drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), fill,
                                    ImGui::GetStyle().FrameRounding);
        }

        const sf::Texture *icon = tryTexture(res, iconPath);
        const float contentWidth = textSize.x + (icon ? iconDim + kButtonIconGap : 0.f);
        float cursorX = pos.x + (size.x - contentWidth) * 0.5f;
        const float centerY = pos.y + size.y * 0.5f;

        if (icon != nullptr)
        {
            const ImVec2 iconPos(cursorX, centerY - iconDim * 0.5f);
            drawList->AddImage(toImTextureID(*icon), iconPos, ImVec2(iconPos.x + iconDim, iconPos.y + iconDim));
            cursorX += iconDim + kButtonIconGap;
        }
        drawList->AddText(font, fontSize, ImVec2(cursorX, centerY - textSize.y * 0.5f),
                          ImGui::GetColorU32(ImGuiCol_Text), label);

        ImGui::PopID();
        return pressed;
    }

    bool iconButton(core::ResourceManager &res, const char *strId, const char *iconPath,
                    const char *tooltip, float size)
    {
        using namespace core::icons;

        ImGui::PushID(strId);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const bool pressed = ImGui::InvisibleButton("##iconButton", ImVec2(size, size));
        const bool hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();

        const char *bgPath = active ? kBtnIconPressed : (hovered ? kBtnIconHover : kBtnIconNormal);
        const sf::Texture *bg = tryTexture(res, bgPath);

        ImDrawList *drawList = ImGui::GetWindowDrawList();
        if (bg != nullptr)
        {
            drawList->AddImage(toImTextureID(*bg), pos, ImVec2(pos.x + size, pos.y + size));
        }
        else
        {
            const ImU32 fill = ImGui::GetColorU32(active ? ImGuiCol_ButtonActive
                                                          : (hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button));
            drawList->AddRectFilled(pos, ImVec2(pos.x + size, pos.y + size), fill,
                                    ImGui::GetStyle().FrameRounding);
        }

        if (const sf::Texture *icon = tryTexture(res, iconPath))
        {
            const float pad = size * 0.22f;
            drawList->AddImage(toImTextureID(*icon), ImVec2(pos.x + pad, pos.y + pad),
                               ImVec2(pos.x + size - pad, pos.y + size - pad));
        }

        if (tooltip != nullptr && hovered)
        {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(tooltip);
            ImGui::EndTooltip();
        }

        ImGui::PopID();
        return pressed;
    }

    bool imageToggle(core::ResourceManager &res, const char *strId, bool &value)
    {
        using namespace core::icons;
        constexpr float kWidth = 56.f;
        constexpr float kHeight = 28.f;

        ImGui::PushID(strId);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::InvisibleButton("##imageToggle", ImVec2(kWidth, kHeight));
        const sf::Texture *tex = tryTexture(res, value ? kToggleOn : kToggleOff);

        ImDrawList *drawList = ImGui::GetWindowDrawList();
        if (tex != nullptr)
        {
            drawList->AddImage(toImTextureID(*tex), pos, ImVec2(pos.x + kWidth, pos.y + kHeight));
        }
        else
        {
            const ImU32 fill = ImGui::GetColorU32(value ? ImGuiCol_CheckMark : ImGuiCol_FrameBg);
            drawList->AddRectFilled(pos, ImVec2(pos.x + kWidth, pos.y + kHeight), fill, kHeight * 0.5f);
        }

        ImGui::PopID();
        if (clicked)
            value = !value;
        return clicked;
    }

    bool inputText(const char *label, std::string &value, ImGuiInputTextFlags flags)
    {
        char buffer[128];
        std::snprintf(buffer, sizeof(buffer), "%s", value.c_str());
        if (ImGui::InputText(label, buffer, sizeof(buffer), flags))
        {
            value = buffer;
            return true;
        }
        return false;
    }

    ImVec4 hpColor(float fraction)
    {
        if (fraction > 0.5f)
            return ImVec4(0.25f, 0.70f, 0.30f, 1.f);
        if (fraction > 0.25f)
            return ImVec4(0.85f, 0.70f, 0.15f, 1.f);
        return ImVec4(0.80f, 0.20f, 0.20f, 1.f);
    }

    void hpBar(const entities::Character &c, const ImVec2 &size)
    {
        const int maxHp = std::max(1, c.maxHp());
        const float fraction = std::clamp(static_cast<float>(c.currentHp()) / static_cast<float>(maxHp), 0.f, 1.f);

        char overlay[48];
        if (c.temporaryHp() > 0)
            std::snprintf(overlay, sizeof(overlay), "%d/%d (+%d)", c.currentHp(), c.maxHp(), c.temporaryHp());
        else
            std::snprintf(overlay, sizeof(overlay), "%d/%d", c.currentHp(), c.maxHp());

        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, hpColor(fraction));
        ImGui::ProgressBar(fraction, size, overlay);
        ImGui::PopStyleColor();
    }

    std::string characterLabel(const entities::Character &c)
    {
        return c.name + " - " + tr(c.classData().displayName) + " " + std::to_string(c.level());
    }

    ImVec4 conditionColor(const std::string &condition)
    {
        static const char *const severe[] = {"Unconscious", "Paralyzed", "Petrified", "Stunned", "Incapacitated"};
        for (const char *name : severe)
            if (condition == name)
                return ImVec4(0.90f, 0.30f, 0.30f, 1.f);
        if (entities::isStandardCondition(condition))
            return ImVec4(0.95f, 0.65f, 0.25f, 1.f);
        return ImVec4(0.45f, 0.75f, 0.95f, 1.f);
    }

    void conditionBadges(const entities::Character &c)
    {
        bool first = true;
        for (const std::string &condition : c.conditions())
        {
            const std::string tag = std::string("[") + tr(condition.c_str()) + "]";
            if (!first)
            {
                // Следующий тег не помещается в строку — переносим на новую.
                const float needed = ImGui::GetStyle().ItemSpacing.x + ImGui::CalcTextSize(tag.c_str()).x;
                if (needed <= ImGui::GetContentRegionAvail().x)
                    ImGui::SameLine();
            }
            ImGui::TextColored(conditionColor(condition), "%s", tag.c_str());
            first = false;
        }
    }

    bool conditionMenu(entities::Character &c)
    {
        bool changed = false;
        ImGui::TextDisabled("%s", tr("Conditions"));
        ImGui::Separator();

        for (const char *name : entities::kStandardConditions)
        {
            bool active = c.hasCondition(name);
            if (ImGui::Checkbox(tr(name), &active))
            {
                c.toggleCondition(name);
                changed = true;
            }
        }

        // Собственные состояния Мастера (не из каталога): показываем, чтобы их можно было снять.
        std::vector<std::string> custom;
        for (const std::string &condition : c.conditions())
            if (!entities::isStandardCondition(condition))
                custom.push_back(condition);
        if (!custom.empty())
        {
            ImGui::Separator();
            ImGui::TextDisabled("%s", tr("Custom conditions"));
            for (const std::string &name : custom)
            {
                bool active = true;
                if (ImGui::Checkbox(tr(name.c_str()), &active))
                {
                    c.removeCondition(name);
                    changed = true;
                }
            }
        }

        if (!c.conditions().empty())
        {
            ImGui::Separator();
            if (ImGui::SmallButton(tr("Clear all")))
            {
                c.clearConditions();
                changed = true;
            }
        }
        return changed;
    }

    std::string equipmentSummary(const entities::Character &c)
    {
        std::string text;
        for (const entities::Item &item : c.inventory().items())
        {
            if (!item.equipped)
                continue;
            if (!text.empty())
                text += ", ";
            text += tr(item.name.c_str());
        }
        return text.empty() ? "-" : text;
    }

    void inventoryTooltip(const entities::Character &c)
    {
        ImGui::BeginTooltip();
        ImGui::Text(tr("%s - %d gp"), c.name.c_str(), c.inventory().gold());
        if (c.inventory().empty())
        {
            ImGui::TextDisabled("%s", tr("Inventory is empty."));
        }
        else
        {
            ImGui::Separator();
            for (const entities::Item &item : c.inventory().items())
            {
                if (item.quantity > 1)
                    ImGui::Text("%s x%d%s", tr(item.name.c_str()), item.quantity, item.equipped ? tr(" (equipped)") : "");
                else
                    ImGui::Text("%s%s", tr(item.name.c_str()), item.equipped ? tr(" (equipped)") : "");
            }
        }
        ImGui::EndTooltip();
    }

    bool confirmRemovePopup(const char *popupId, const std::string &name)
    {
        bool confirmed = false;
        const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::Text(tr("Remove \"%s\" from the roster?"), name.c_str());
            ImGui::Separator();
            if (ImGui::Button(tr("Remove")))
            {
                confirmed = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(tr("Cancel")))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        return confirmed;
    }

    void drawAutosaveToast(const std::string &text, float remainingSeconds)
    {
        if (remainingSeconds <= 0.f || text.empty())
            return;

        const float alpha = std::clamp(remainingSeconds / 0.4f, 0.f, 1.f);
        const ImGuiViewport *viewport = ImGui::GetMainViewport();
        const float pad = ImGui::GetFontSize();
        const ImVec2 pos(viewport->WorkPos.x + viewport->WorkSize.x - pad,
                         viewport->WorkPos.y + pad);

        ImGui::SetNextWindowPos(pos, ImGuiCond_Always, ImVec2(1.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.08f, 0.22f, 0.11f, 0.92f * alpha));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.32f, 0.85f, 0.42f, 0.95f * alpha));

        constexpr ImGuiWindowFlags kToastFlags = ImGuiWindowFlags_NoDecoration |
                                                 ImGuiWindowFlags_AlwaysAutoResize |
                                                 ImGuiWindowFlags_NoSavedSettings |
                                                 ImGuiWindowFlags_NoFocusOnAppearing |
                                                 ImGuiWindowFlags_NoNav |
                                                 ImGuiWindowFlags_NoInputs;
        if (ImGui::Begin("##autosave_toast", nullptr, kToastFlags))
            ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.55f, alpha), "%s", text.c_str());
        ImGui::End();

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
    }

} // namespace dnd::gui
