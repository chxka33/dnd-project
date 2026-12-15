#include "gui/editor/EditorWidgets.hpp"

#include "core/Localization.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

using dnd::core::i18n::tr;

namespace dnd::gui::editor
{
    using namespace dnd::scenario;

    namespace
    {
        std::size_t nextUtf8(const std::string &s, std::size_t pos)
        {
            if (pos >= s.size())
                return s.size();
            ++pos;
            while (pos < s.size() && (static_cast<unsigned char>(s[pos]) & 0xC0) == 0x80)
                ++pos;
            return pos;
        }

        std::size_t prevUtf8(const std::string &s, std::size_t pos)
        {
            if (pos == 0)
                return 0;
            --pos;
            while (pos > 0 && (static_cast<unsigned char>(s[pos]) & 0xC0) == 0x80)
                --pos;
            return pos;
        }

        int resizeCallback(ImGuiInputTextCallbackData *data)
        {
            if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
            {
                auto *str = static_cast<std::string *>(data->UserData);
                str->resize(static_cast<std::size_t>(data->BufTextLen));
                data->Buf = str->data();
            }
            return 0;
        }

        float measureImGuiText(const char *begin, const char *end)
        {
            return ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.f, begin, end).x;
        }

        // Состояние мягких переносов для единственного активного поля ввода ImGui.
        struct ActiveWrapState
        {
            ImGuiID id = 0;
            std::string rawText;
            std::string wrappedText;
            std::vector<int> softBreaks;
            std::vector<int> initialSoftBreaks;
            float wrapWidth = 0.f;
        };

        ActiveWrapState &activeWrapState()
        {
            static ActiveWrapState state;
            return state;
        }

        struct WrapCallbackContext
        {
            ImGuiID widgetId = 0;
            std::string *displayBuf = nullptr;
            const std::string *sourceValue = nullptr;
            const std::string *initialWrapped = nullptr;
            const std::vector<int> *initialSoftBreaks = nullptr;
            float wrapWidth = 0.f;
            bool allowNewlines = true;
        };

        void applyWrappedBuffer(ImGuiInputTextCallbackData *data, const std::string &newWrapped,
                                int newCursor, int newSelStart, int newSelEnd)
        {
            const std::string current(data->Buf, static_cast<std::size_t>(data->BufTextLen));
            if (current != newWrapped)
            {
                data->DeleteChars(0, data->BufTextLen);
                if (!newWrapped.empty())
                    data->InsertChars(0, newWrapped.c_str(), newWrapped.c_str() + newWrapped.size());
                data->CursorPos = std::clamp(newCursor, 0, data->BufTextLen);
                data->SelectionStart = std::clamp(newSelStart, 0, data->BufTextLen);
                data->SelectionEnd = std::clamp(newSelEnd, 0, data->BufTextLen);
            }
        }

        int wrapInputCallback(ImGuiInputTextCallbackData *data)
        {
            auto *ctx = static_cast<WrapCallbackContext *>(data->UserData);
            if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
            {
                ctx->displayBuf->resize(static_cast<std::size_t>(data->BufTextLen));
                data->Buf = ctx->displayBuf->data();
                return 0;
            }

            ActiveWrapState &active = activeWrapState();
            const bool needsInit = (active.id != ctx->widgetId);

            if (data->EventFlag == ImGuiInputTextFlags_CallbackAlways)
            {
                if (needsInit)
                {
                    active.id = ctx->widgetId;
                    active.rawText = *ctx->sourceValue;
                    active.wrappedText = *ctx->initialWrapped;
                    active.softBreaks = *ctx->initialSoftBreaks;
                    active.initialSoftBreaks = *ctx->initialSoftBreaks;
                    active.wrapWidth = ctx->wrapWidth;
                    return 0;
                }
                if (std::abs(active.wrapWidth - ctx->wrapWidth) > 1.f)
                {
                    std::vector<int> positions = {data->CursorPos, data->SelectionStart, data->SelectionEnd};
                    const std::string current(data->Buf, static_cast<std::size_t>(data->BufTextLen));
                    std::string raw = unwrapSoftBreaks(current, active.softBreaks, &positions);
                    SoftWrapResult rewrapped = wrapTextForWidth(raw, ctx->wrapWidth, measureImGuiText, &positions);
                    applyWrappedBuffer(data, rewrapped.text, positions[0], positions[1], positions[2]);
                    active.rawText = std::move(raw);
                    active.wrappedText = std::move(rewrapped.text);
                    active.softBreaks = std::move(rewrapped.softBreaks);
                    active.wrapWidth = ctx->wrapWidth;
                }
                return 0;
            }

            if (data->EventFlag == ImGuiInputTextFlags_CallbackEdit)
            {
                if (needsInit)
                {
                    active.id = ctx->widgetId;
                    active.rawText = *ctx->sourceValue;
                    active.wrappedText = *ctx->initialWrapped;
                    active.softBreaks = *ctx->initialSoftBreaks;
                    active.initialSoftBreaks = *ctx->initialSoftBreaks;
                    active.wrapWidth = ctx->wrapWidth;
                }

                const std::string current(data->Buf, static_cast<std::size_t>(data->BufTextLen));
                bool deletedSoftBreak = false;
                const std::vector<int> surviving =
                    surviveSoftBreaks(active.wrappedText, active.softBreaks, current, data->CursorPos, &deletedSoftBreak);

                std::vector<int> positions = {data->CursorPos, data->SelectionStart, data->SelectionEnd};
                std::string raw = unwrapSoftBreaks(current, surviving, &positions);

                // Если Backspace / Delete удалил только невидимый мягкий перенос —
                // удаляем реальный символ рядом с курсором, чтобы клавиша не «застревала».
                if (deletedSoftBreak && raw == active.rawText)
                {
                    const std::size_t cur = static_cast<std::size_t>(
                        std::clamp(positions[0], 0, static_cast<int>(raw.size())));
                    if (ImGui::IsKeyPressed(ImGuiKey_Delete) && cur < raw.size())
                    {
                        const std::size_t next = nextUtf8(raw, cur);
                        raw.erase(cur, next - cur);
                        positions[0] = positions[1] = positions[2] = static_cast<int>(cur);
                    }
                    else if (cur > 0)
                    {
                        const std::size_t prev = prevUtf8(raw, cur);
                        raw.erase(prev, cur - prev);
                        positions[0] = positions[1] = positions[2] = static_cast<int>(prev);
                    }
                }

                if (!ctx->allowNewlines)
                {
                    std::string cleaned;
                    cleaned.reserve(raw.size());
                    std::vector<int> removedOffsets;
                    for (std::size_t i = 0; i < raw.size(); ++i)
                    {
                        if (raw[i] == '\r' || raw[i] == '\n')
                            removedOffsets.push_back(static_cast<int>(i));
                        else
                            cleaned.push_back(raw[i]);
                    }
                    if (!removedOffsets.empty())
                    {
                        for (int &pos : positions)
                        {
                            const auto it = std::lower_bound(removedOffsets.begin(), removedOffsets.end(), pos);
                            pos -= static_cast<int>(it - removedOffsets.begin());
                        }
                        raw = std::move(cleaned);
                    }
                }

                SoftWrapResult rewrapped = wrapTextForWidth(raw, ctx->wrapWidth, measureImGuiText, &positions);
                applyWrappedBuffer(data, rewrapped.text, positions[0], positions[1], positions[2]);

                active.rawText = std::move(raw);
                active.wrappedText = std::move(rewrapped.text);
                active.softBreaks = std::move(rewrapped.softBreaks);
                active.wrapWidth = ctx->wrapWidth;
            }
            return 0;
        }

        bool hasHiddenLabel(const char *label)
        {
            return label != nullptr && label[0] == '#' && label[1] == '#';
        }

        bool inputAutoWrapped(const char *label, std::string &value, int minLines, int maxLines,
                              bool allowNewlines, ImGuiInputTextFlags flags)
        {
            const ImGuiID widgetId = ImGui::GetID(label);
            const ImGuiStyle &style = ImGui::GetStyle();
            const bool hidden = hasHiddenLabel(label);
            const float boxWidth = hidden ? -FLT_MIN : 0.f;
            const float availWidth = hidden ? ImGui::GetContentRegionAvail().x : ImGui::CalcItemWidth();
            const float wrapWidth = std::max(40.f, availWidth - style.FramePadding.x * 2.f - style.ScrollbarSize - 4.f);

            ActiveWrapState &active = activeWrapState();
            std::string displayBuf;
            std::vector<int> initialSoftBreaks;
            if (active.id == widgetId && active.rawText == value && std::abs(active.wrapWidth - wrapWidth) <= 1.f)
            {
                displayBuf = active.wrappedText;
                initialSoftBreaks = active.softBreaks;
            }
            else
            {
                SoftWrapResult wrapped = wrapTextForWidth(value, wrapWidth, measureImGuiText);
                displayBuf = std::move(wrapped.text);
                initialSoftBreaks = std::move(wrapped.softBreaks);
            }
            const std::string initialWrapped = displayBuf;

            int lineCount = 1;
            for (char ch : displayBuf)
                if (ch == '\n')
                    ++lineCount;
            const int visibleLines = std::clamp(lineCount, std::max(1, minLines), std::max(minLines, maxLines));
            const float height = ImGui::GetTextLineHeight() * static_cast<float>(visibleLines) +
                                 style.FramePadding.y * 2.f;

            WrapCallbackContext ctx;
            ctx.widgetId = widgetId;
            ctx.displayBuf = &displayBuf;
            ctx.sourceValue = &value;
            ctx.initialWrapped = &initialWrapped;
            ctx.initialSoftBreaks = &initialSoftBreaks;
            ctx.wrapWidth = wrapWidth;
            ctx.allowNewlines = allowNewlines;

            ImGuiInputTextFlags fullFlags = flags |
                                            ImGuiInputTextFlags_CallbackResize |
                                            ImGuiInputTextFlags_CallbackEdit |
                                            ImGuiInputTextFlags_CallbackAlways;
            if (!allowNewlines)
                fullFlags |= ImGuiInputTextFlags_CtrlEnterForNewLine;

            const bool edited = ImGui::InputTextMultiline(label, displayBuf.data(), displayBuf.capacity() + 1,
                                                          ImVec2(boxWidth, height), fullFlags,
                                                          wrapInputCallback, &ctx);

            bool valueChanged = false;
            if (edited)
            {
                std::string newRaw;
                if (active.id == widgetId && displayBuf == active.wrappedText)
                    newRaw = active.rawText;
                else if (active.id == widgetId)
                    newRaw = unwrapSoftBreaks(displayBuf, active.initialSoftBreaks);
                else
                    newRaw = unwrapSoftBreaks(displayBuf, initialSoftBreaks);

                if (newRaw != value)
                {
                    value = std::move(newRaw);
                    valueChanged = true;
                }
            }

            if (!ImGui::IsItemActive() && active.id == widgetId)
                active.id = 0;

            return valueChanged;
        }
    } // namespace

    SoftWrapResult wrapTextForWidth(const std::string &input, float maxWidth,
                                    const std::function<float(const char *, const char *)> &measureWidth,
                                    std::vector<int> *positions)
    {
        SoftWrapResult out;
        out.text.reserve(input.size() + 16);

        if (maxWidth <= 0.f || input.empty())
        {
            out.text = input;
            return out;
        }

        std::vector<int> rawBreakOffsets;
        std::size_t paraStart = 0;
        while (paraStart <= input.size())
        {
            const std::size_t nlPos = input.find('\n', paraStart);
            const std::size_t paraEnd = (nlPos == std::string::npos) ? input.size() : nlPos;

            std::size_t lineStart = paraStart;
            std::size_t cpStart = paraStart;
            std::size_t lastBreakAfter = std::string::npos;
            float lineWidth = 0.f;

            while (cpStart < paraEnd)
            {
                const std::size_t cpEnd = nextUtf8(input, cpStart);
                const float cpWidth = measureWidth(input.data() + cpStart, input.data() + cpEnd);

                if (cpStart > lineStart && lineWidth + cpWidth > maxWidth)
                {
                    const std::size_t breakPos =
                        (lastBreakAfter != std::string::npos && lastBreakAfter > lineStart && lastBreakAfter <= cpStart)
                            ? lastBreakAfter
                            : cpStart;

                    out.text.append(input, lineStart, breakPos - lineStart);
                    out.softBreaks.push_back(static_cast<int>(out.text.size()));
                    out.text.push_back('\n');
                    rawBreakOffsets.push_back(static_cast<int>(breakPos));

                    lineStart = breakPos;
                    cpStart = breakPos;
                    lastBreakAfter = std::string::npos;
                    lineWidth = 0.f;
                    continue;
                }

                lineWidth += cpWidth;
                if (input[cpStart] == ' ' || input[cpStart] == '\t')
                    lastBreakAfter = cpEnd;
                cpStart = cpEnd;
            }

            out.text.append(input, lineStart, paraEnd - lineStart);

            if (nlPos == std::string::npos)
                break;
            out.text.push_back('\n');
            paraStart = nlPos + 1;
        }

        if (positions != nullptr && !rawBreakOffsets.empty())
        {
            for (int &pos : *positions)
            {
                const auto it = std::upper_bound(rawBreakOffsets.begin(), rawBreakOffsets.end(), pos);
                pos += static_cast<int>(it - rawBreakOffsets.begin());
            }
        }
        return out;
    }

    std::string unwrapSoftBreaks(const std::string &wrapped, const std::vector<int> &softBreaks,
                                 std::vector<int> *positions)
    {
        if (softBreaks.empty())
            return wrapped;

        std::string raw;
        raw.reserve(wrapped.size());
        std::size_t breakIdx = 0;
        for (std::size_t i = 0; i < wrapped.size(); ++i)
        {
            while (breakIdx < softBreaks.size() && softBreaks[breakIdx] < static_cast<int>(i))
                ++breakIdx;
            if (breakIdx < softBreaks.size() && softBreaks[breakIdx] == static_cast<int>(i) && wrapped[i] == '\n')
            {
                ++breakIdx;
                continue;
            }
            raw.push_back(wrapped[i]);
        }

        if (positions != nullptr)
        {
            for (int &pos : *positions)
            {
                int shift = 0;
                for (int sb : softBreaks)
                {
                    if (sb >= pos)
                        break;
                    if (sb >= 0 && static_cast<std::size_t>(sb) < wrapped.size() && wrapped[static_cast<std::size_t>(sb)] == '\n')
                        ++shift;
                }
                pos -= shift;
            }
        }
        return raw;
    }

    std::vector<int> surviveSoftBreaks(const std::string &prevWrapped, const std::vector<int> &prevSoftBreaks,
                                       const std::string &current, int cursorPos,
                                       bool *deletedSoftBreak)
    {
        if (deletedSoftBreak != nullptr)
            *deletedSoftBreak = false;
        if (prevSoftBreaks.empty())
            return {};

        const int prevLen = static_cast<int>(prevWrapped.size());
        const int currLen = static_cast<int>(current.size());
        int maxPrefix = std::min(prevLen, currLen);
        if (currLen > prevLen)
        {
            const int inserted = currLen - prevLen;
            if (cursorPos >= inserted && cursorPos <= currLen)
                maxPrefix = std::min(maxPrefix, cursorPos - inserted);
        }
        else if (currLen < prevLen)
        {
            if (cursorPos >= 0 && cursorPos <= currLen)
                maxPrefix = std::min(maxPrefix, cursorPos);
        }

        int prefix = 0;
        while (prefix < maxPrefix &&
               prevWrapped[static_cast<std::size_t>(prefix)] == current[static_cast<std::size_t>(prefix)])
            ++prefix;

        const int maxSuffix = std::min(prevLen - prefix, currLen - prefix);
        int suffix = 0;
        while (suffix < maxSuffix &&
               prevWrapped[static_cast<std::size_t>(prevLen - 1 - suffix)] ==
                   current[static_cast<std::size_t>(currLen - 1 - suffix)])
            ++suffix;

        const int delta = currLen - prevLen;
        std::vector<int> surviving;
        surviving.reserve(prevSoftBreaks.size());
        for (int pos : prevSoftBreaks)
        {
            if (pos < prefix)
            {
                if (pos >= 0 && pos < currLen && current[static_cast<std::size_t>(pos)] == '\n')
                    surviving.push_back(pos);
            }
            else if (pos >= prevLen - suffix)
            {
                const int shifted = pos + delta;
                if (shifted >= 0 && shifted < currLen && current[static_cast<std::size_t>(shifted)] == '\n')
                    surviving.push_back(shifted);
            }
        }

        if (deletedSoftBreak != nullptr && currLen + 1 == prevLen && prefix + suffix == currLen)
        {
            *deletedSoftBreak = std::binary_search(prevSoftBreaks.begin(), prevSoftBreaks.end(), prefix);
        }
        return surviving;
    }

    bool inputTextStd(const char *label, std::string &value, ImGuiInputTextFlags flags)
    {
        flags |= ImGuiInputTextFlags_CallbackResize;
        return ImGui::InputText(label, value.data(), value.capacity() + 1, flags, resizeCallback, &value);
    }

    bool inputWrappedTextStd(const char *label, std::string &value, int minLines, int maxLines,
                             ImGuiInputTextFlags flags)
    {
        return inputAutoWrapped(label, value, minLines, maxLines, false, flags);
    }

    bool inputMultilineStd(const char *label, std::string &value, int lines, ImGuiInputTextFlags flags)
    {
        return inputAutoWrapped(label, value, lines, lines, true, flags);
    }

    bool intField(const char *label, int &value, int lo, int hi, int step)
    {
        bool changed = ImGui::InputInt(label, &value, step, step * 5);
        if (!ImGui::IsItemActive() && (value < lo || value > hi))
        {
            value = std::clamp(value, lo, hi);
            changed = true;
        }
        return changed;
    }

    bool nodeCombo(const char *label, const ScenarioGraph &graph, NodeId &target, const NodeId &self)
    {
        auto describe = [&](const NodeId &id)
        {
            const Node *node = graph.find(id);
            if (!node)
                return std::string(tr("(missing) ")) + id;
            return node->title.empty() ? id : node->title + "  [" + id + "]";
        };

        const std::string preview = target.empty() ? std::string(tr("(none)")) : describe(target);

        bool changed = false;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo(label, preview.c_str()))
        {
            if (ImGui::Selectable(tr("(none)"), target.empty()))
            {
                target.clear();
                changed = true;
            }
            for (const NodeId &id : graph.order())
            {
                if (id == self)
                    continue;
                ImGui::PushID(id.c_str());
                if (ImGui::Selectable(describe(id).c_str(), id == target))
                {
                    target = id;
                    changed = true;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        return changed;
    }

    const char *nodeTypeLabel(NodeType type)
    {
        switch (type)
        {
        case NodeType::Story:
            return tr("Story scene");
        case NodeType::Choice:
            return tr("Fork (choice)");
        case NodeType::Random:
            return tr("Random table");
        }
        return "";
    }

    ImU32 nodeTypeColor(NodeType type)
    {
        switch (type)
        {
        case NodeType::Story:
            return IM_COL32(70, 100, 140, 255);
        case NodeType::Choice:
            return IM_COL32(170, 120, 40, 255);
        case NodeType::Random:
            return IM_COL32(120, 70, 150, 255);
        }
        return IM_COL32(90, 90, 90, 255);
    }

    ImVec4 nodeTypeColorVec(NodeType type)
    {
        return ImGui::ColorConvertU32ToFloat4(nodeTypeColor(type));
    }

    std::string truncateUtf8(const std::string &text, std::size_t maxChars)
    {
        std::size_t chars = 0;
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            // Байты-продолжения (10xxxxxx) не начинают нового символа.
            if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80)
            {
                if (chars == maxChars)
                    return text.substr(0, i) + "...";
                ++chars;
            }
        }
        return text;
    }

} // namespace dnd::gui::editor
