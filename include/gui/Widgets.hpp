#pragma once

#include "core/ResourceManager.hpp"
#include "entities/Character.hpp"

#include <imgui.h>

#include <string>

/// Небольшие общие виджеты ImGui для экранов персонажей.
namespace dnd::gui
{

    /// Кнопка с текстурным фоном (9-slice, набор Emberhold) вместо плоского прямоугольника ImGui.
    /// size.x == 0 - подогнать по тексту/иконке (как обычный ImGui::Button); size.x > 0 - минимальная
    /// ширина (кнопка расширится, если текст не влезает); size.x < 0 - на всю ширину (-1 = до края),
    /// текст уменьшается, если не влезает; size.y > 0 - фиксированная высота. iconPath,
    /// если задан, - путь к текстуре иконки (ResourceManager, напр. core::icons::kScroll).
    /// strId задаёт уникальный ID виджета независимо от отображаемого (переводимого) текста.
    /// fontScale масштабирует именно текст+иконку этой кнопки (не зависит от SetWindowFontScale,
    /// т.к. фон/текст рисуются вручную через ImDrawList) - удобно для крупных кнопок меню.
    bool texturedButton(core::ResourceManager &res, const char *strId, const char *label,
                        ImVec2 size = ImVec2(0.f, 0.f), const char *iconPath = nullptr,
                        float fontScale = 1.f);

    /// Масштаб шрифта (<= fontScale), при котором label (и иконка) помещается в кнопку size.
    /// Нужен, чтобы подогнать текст сразу у нескольких кнопок к одному размеру.
    float buttonFitScale(const char *label, bool hasIcon, const ImVec2 &size, float fontScale = 1.f);

    /// Квадратная кнопка-иконка (фон btn_icon_*, 56x56) без текста, с тултипом по наведению.
    bool iconButton(core::ResourceManager &res, const char *strId, const char *iconPath,
                    const char *tooltip = nullptr, float size = 30.f);

    /// Текстурный переключатель on/off (toggle_on/off). Возвращает true, если значение изменилось
    /// в этом кадре; актуальное значение возвращается через value.
    bool imageToggle(core::ResourceManager &res, const char *strId, bool &value);

    /// Переносит следующий виджет на ту же строку, только если он шириной nextWidth помещается
    /// в оставшееся пространство текущей области (окна, боковой панели или ячейки таблицы).
    bool sameLineIfFits(float nextWidth);

    /// Ширина обычной или компактной кнопки ImGui (с учётом скрытой части после "##").
    float buttonWidth(const char *label);

    /// Ширина ImGui::RadioButton / ImGui::Checkbox (с учётом скрытой части после "##").
    float radioButtonWidth(const char *label);
    float checkboxWidth(const char *label);

    /// Ширина texturedButton (без учёта сжатия под доступную ширину, если size.x >= 0).
    float texturedButtonWidth(const char *label, ImVec2 size = ImVec2(0.f, 0.f),
                              bool hasIcon = false, float fontScale = 1.f);

    /// Кнопка, которая никогда не вылезает за правую границу области: если подпись не помещается
    /// в одну строку, текст автоматически переносится внутри кнопки на несколько строк.
    bool wrappedButton(const char *label, bool small = false);

    /// Ставит кнопку на ту же строку, если она помещается; иначе переносит на следующую строку.
    /// Если кнопка сама шире области — переносит текст внутри кнопки.
    bool sameLineButton(const char *label, bool small = false);

    /// Поле ввода для std::string (stdlib-обёртка ImGui в проект не входит).
    bool inputText(const char *label, std::string &value, ImGuiInputTextFlags flags = 0);

    /// Цвет полоски здоровья: зелёный -> жёлтый -> красный.
    ImVec4 hpColor(float fraction);

    /// Полоска HP с подписью "12/27" (и "+5" для временных HP).
    void hpBar(const entities::Character &c, const ImVec2 &size = ImVec2(-FLT_MIN, 0.f));

    /// Подпись персонажа для списков: "Thorin - Fighter 3".
    std::string characterLabel(const entities::Character &c);

    /// Цвет бейджа состояния: тяжёлые (без сознания, паралич...) — красный, прочие стандартные
    /// эффекты — оранжевый, собственные состояния Мастера — голубой.
    ImVec4 conditionColor(const std::string &condition);

    /// Цветные теги состояний персонажа в одну строку с переносом по ширине. Ничего не рисует,
    /// если состояний нет — вызывающий сам решает, что показать вместо этого.
    void conditionBadges(const entities::Character &c);

    /// Содержимое выпадающего окна «Состояния»: флажки для всех стандартных состояний D&D
    /// и для собственных состояний персонажа. Вызывать внутри BeginPopup. Возвращает true,
    /// если набор состояний изменился в этом кадре.
    bool conditionMenu(entities::Character &c);

    /// Экипированные доспех, щит и оружие через запятую ("Chain Mail, Shield, Longsword") или "-".
    std::string equipmentSummary(const entities::Character &c);

    /// Всплывающая подсказка со всем инвентарём и золотом. Вызывать после виджета, над которым
    /// навели мышь (внутри if (ImGui::IsItemHovered())).
    void inventoryTooltip(const entities::Character &c);

    /// Модальное окно подтверждения удаления. Вызывать каждый кадр в том же ID-контексте,
    /// где был OpenPopup(popupId). Возвращает true один раз — когда пользователь нажал "Remove".
    bool confirmRemovePopup(const char *popupId, const std::string &name);

    /// Зелёное всплывающее уведомление об автосохранении в правом верхнем углу экрана.
    void drawAutosaveToast(const std::string &text, float remainingSeconds);

} // namespace dnd::gui
