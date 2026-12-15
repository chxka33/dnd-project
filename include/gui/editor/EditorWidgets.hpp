#pragma once

#include "scenario/ScenarioGraph.hpp"

#include <imgui.h>

#include <functional>
#include <string>
#include <vector>

/// Общие виджеты редактора сценариев (модуль 2.2).
namespace dnd::gui::editor
{

    /// Результат мягкого переноса UTF-8 текста по ширине (для редактора и тестов).
    struct SoftWrapResult
    {
        std::string text;
        std::vector<int> softBreaks; ///< Отсортированные байтовые смещения вставленных мягких '\n'.
    };

    /// Вставляет мягкие '\n' в UTF-8 текст так, чтобы строки не превышали maxWidth.
    /// Исходные символы не удаляются: unwrapSoftBreaks восстанавливает исходную строку 1-в-1.
    /// Если передан positions, байтовые позиции сдвигаются вслед за вставленными '\n'.
    SoftWrapResult wrapTextForWidth(const std::string &input, float maxWidth,
                                    const std::function<float(const char *, const char *)> &measureWidth,
                                    std::vector<int> *positions = nullptr);

    /// Удаляет мягкие '\n' по байтовым смещениям softBreaks, сдвигая positions.
    std::string unwrapSoftBreaks(const std::string &wrapped, const std::vector<int> &softBreaks,
                                 std::vector<int> *positions = nullptr);

    /// Определяет, какие мягкие '\n' из prevSoftBreaks сохранились в current после правки.
    /// deletedSoftBreak становится true, если правка удалила ровно один мягкий '\n'.
    std::vector<int> surviveSoftBreaks(const std::string &prevWrapped, const std::vector<int> &prevSoftBreaks,
                                       const std::string &current, int cursorPos,
                                       bool *deletedSoftBreak = nullptr);

    /// Однострочное поле для std::string произвольной длины (аналог imgui_stdlib).
    bool inputTextStd(const char *label, std::string &value, ImGuiInputTextFlags flags = 0);

    /// Поле с автопереносом строк для заголовков, вариантов выбора и исходов в редакторе:
    /// начинается с minLines (обычно 1) и расширяется до maxLines по мере переноса.
    /// В value переносы строк не сохраняются (Enter завершает ввод).
    bool inputWrappedTextStd(const char *label, std::string &value, int minLines = 1, int maxLines = 4,
                             ImGuiInputTextFlags flags = 0);

    /// Многострочное поле для std::string с автоматическим переносом длинных строк по ширине.
    bool inputMultilineStd(const char *label, std::string &value, int lines, ImGuiInputTextFlags flags = 0);

    /// Целое поле: значение зажимается в [lo, hi], когда поле теряет фокус
    /// (пока Мастер печатает, число не «прыгает»).
    bool intField(const char *label, int &value, int lo, int hi, int step = 1);

    /// Выбор целевого узла из списка сцен сценария (пункт «(none)» — убрать связь).
    /// self исключается из списка (переходы «в себя» редактор не создаёт).
    bool nodeCombo(const char *label, const scenario::ScenarioGraph &graph,
                   scenario::NodeId &target, const scenario::NodeId &self);

    const char *nodeTypeLabel(scenario::NodeType type);
    ImU32 nodeTypeColor(scenario::NodeType type);
    ImVec4 nodeTypeColorVec(scenario::NodeType type);

    /// Обрезает UTF-8 строку до maxChars символов (а не байтов), добавляя "..." при обрезке.
    std::string truncateUtf8(const std::string &text, std::size_t maxChars);

} // namespace dnd::gui::editor
