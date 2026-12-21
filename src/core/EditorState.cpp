#include "core/EditorState.hpp"

#include "core/Application.hpp"
#include "core/Icons.hpp"
#include "core/UiScale.hpp"
#include "entities/ItemPresets.hpp"
#include "gui/Widgets.hpp"
#include "gui/editor/EditorOps.hpp"
#include "gui/editor/EditorWidgets.hpp"
#include "scenario/CharacterSerializer.hpp"
#include "scenario/ScenarioSerializer.hpp"
#include "utils/ExecutablePath.hpp"
#include "utils/FileDialog.hpp"

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Keyboard.hpp>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>
#include "core/Localization.hpp"

using dnd::core::i18n::tr;

namespace dnd::core
{
    using namespace dnd::scenario;
    namespace ed = dnd::gui::editor;

    // ------------------------------------------------------------------ жизненный цикл

    void EditorState::onEnter()
    {
        m_previousScale = ImGui::GetIO().FontGlobalScale;
        applyAdaptiveScale();
        entities::registerRosterItems(context().roster);
        const std::filesystem::path charactersDir = utils::userDataDir();
        std::error_code ec;
        if (std::filesystem::is_directory(charactersDir, ec))
        {
            for (const auto &entry : std::filesystem::directory_iterator(charactersDir, ec))
            {
                if (entry.is_regular_file() && entry.path().extension() == ".dndch")
                {
                    entities::Roster saved;
                    if (!CharacterSerializer::loadRosterFromFile(entry.path(), saved))
                        (void)CharacterSerializer::loadFromFile(entry.path());
                }
            }
        }
        resetScenario();
    }

    void EditorState::onExit()
    {
        ImGui::GetIO().FontGlobalScale = m_previousScale;
    }

    void EditorState::update(sf::Time dt)
    {
        const AppConfig &cfg = context().config;
        if (!m_autosave.step(dt, cfg.autosaveEnabled, cfg.autosaveIntervalMinutes))
            return;

        const std::string current = snapshot();
        if (!m_autosave.needsSave(current))
            return;

        if (!m_documentPath.empty())
        {
            if (saveTo(m_documentPath))
            {
                const std::string fileName = std::filesystem::u8path(m_documentPath).filename().u8string();
                m_autosave.markAutosaved(m_savedSnapshot, std::string(tr("Auto-saved: ")) + fileName);
                setStatus(std::string(tr("Auto-saved: ")) + m_documentPath, false);
            }
            return;
        }

        const std::filesystem::path target = autosaveFilePath(cfg, "autosave_scenario.dndsc");
        std::string error;
        if (ScenarioSerializer::saveToFile(m_graph, target, &error))
        {
            m_savedSnapshot = current;
            m_autosave.markAutosaved(current, std::string(tr("Auto-saved: ")) + target.filename().u8string());
            setStatus(std::string(tr("Auto-saved: ")) + target.u8string(), false);
        }
        else
        {
            setStatus(std::string(tr("Auto-save failed: ")) + error, true);
        }
    }

    void EditorState::applyAdaptiveScale()
    {
        applyUiScale(context().window.getSize(), context().config.uiScale);
    }

    void EditorState::handleEvent(const sf::Event &event)
    {
        if (event.type != sf::Event::KeyPressed || event.key.code != sf::Keyboard::Escape)
            return;
        // Открыт список или диалог — Esc закрывает его, а не весь экран.
        if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
            return;
        if (m_canvas.isInteracting())
        {
            m_canvas.cancelInteraction();
            return;
        }
        requestAction(Pending::Exit);
    }

    // ------------------------------------------------------------------ сценарий: новый / сохранить / загрузить

    std::string EditorState::snapshot() const
    {
        return ScenarioSerializer::toJson(m_graph).dump();
    }

    bool EditorState::isDirty() const
    {
        return snapshot() != m_savedSnapshot;
    }

    void EditorState::setStatus(std::string text, bool error)
    {
        m_status = std::move(text);
        m_statusIsError = error;
    }

    void EditorState::resetScenario()
    {
        m_graph = ScenarioGraph{};
        m_graph.title = tr("Untitled scenario");
        m_canvas.clearSelection();
        m_canvas.fitToContent();
        m_bestiary.reset();
        m_documentPath.clear();
        m_savedSnapshot = snapshot();
        m_autosave.reset(m_savedSnapshot);
    }

    bool EditorState::saveTo(const std::string &path)
    {
        std::string error;
        if (!ScenarioSerializer::saveToFile(m_graph, std::filesystem::u8path(path), &error))
        {
            setStatus(std::string(tr("Save failed: ")) + error, true);
            return false;
        }
        m_documentPath = path;
        m_lastPath = path;
        m_savedSnapshot = snapshot();
        m_autosave.markSaved(m_savedSnapshot);
        setStatus(std::string(tr("Saved: ")) + path, false);
        return true;
    }

    /// «Save»: в уже открытый файл без вопросов, иначе — как «Save as...».
    bool EditorState::save()
    {
        return canQuickSave() ? saveTo(m_documentPath) : saveAs();
    }

    /// «Save as...»: системное окно сохранения (ОС сама спросит о перезаписи).
    bool EditorState::saveAs()
    {
        namespace fs = std::filesystem;
        const fs::path last = fs::u8path(m_documentPath.empty() ? m_lastPath : m_documentPath);
        std::string name = last.empty() ? std::string() : last.stem().u8string();
        if (name.empty())
        {
            const bool isUntitled = m_graph.title.empty() ||
                                    m_graph.title == "Untitled scenario" ||
                                    m_graph.title == tr("Untitled scenario");
            name = isUntitled ? "new_scenario" : m_graph.title;
        }

        const utils::FileDialogResult picked = utils::saveFileDialog(utils::kScenarioFile, utils::dialogStartDir(last), name);
        if (!picked.error.empty())
            setStatus(std::string(tr("File dialog failed: ")) + picked.error, true);
        if (!picked.path)
            return false;
        return saveTo(picked.path->u8string());
    }

    /// «Save» в окне несохранённых изменений сохраняет в открытый файл без диалога.
    bool EditorState::canQuickSave() const
    {
        return !m_documentPath.empty();
    }

    void EditorState::openScenario()
    {
        namespace fs = std::filesystem;
        const fs::path last = fs::u8path(m_documentPath.empty() ? m_lastPath : m_documentPath);
        const utils::FileDialogResult picked = utils::openFileDialog(utils::kScenarioFile, utils::dialogStartDir(last));
        if (!picked.error.empty())
            setStatus(std::string(tr("File dialog failed: ")) + picked.error, true);
        if (picked.path)
            loadScenario(picked.path->u8string());
    }

    void EditorState::loadScenario(const std::string &path)
    {
        std::string error;
        std::unique_ptr<ScenarioGraph> loaded = ScenarioSerializer::loadFromFile(std::filesystem::u8path(path), &error);
        if (!loaded)
        {
            setStatus(std::string(tr("Load failed: ")) + error, true);
            return;
        }
        m_graph = std::move(*loaded);
        m_canvas.clearSelection();
        m_canvas.fitToContent();
        m_bestiary.reset();
        m_documentPath = path;
        m_lastPath = path;
        m_savedSnapshot = snapshot();
        m_autosave.reset(m_savedSnapshot);
        setStatus(std::string(tr("Loaded: ")) + path, false);
    }

    void EditorState::requestAction(Pending action)
    {
        if (isDirty())
        {
            m_pending = action;
            m_openUnsavedPopup = true;
            return;
        }
        performAction(action);
    }

    void EditorState::performAction(Pending action)
    {
        m_pending = Pending::None;
        switch (action)
        {
        case Pending::Exit:
            context().states.requestPop();
            break;
        case Pending::New:
            resetScenario();
            setStatus(tr("New scenario"), false);
            break;
        case Pending::Load:
            openScenario();
            break;
        case Pending::None:
            break;
        }
    }

    // ------------------------------------------------------------------ интерфейс

    void EditorState::drawToolbar()
    {
        // --- строка 1: файл (системные окна открытия / сохранения) ---
        if (gui::texturedButton(context().resources, "editor_back", tr("Back"), ImVec2(0.f, 0.f), icons::kArrowLeft))
            requestAction(Pending::Exit);
        if (gui::sameLineButton(tr("New")))
            requestAction(Pending::New);
        if (gui::sameLineButton(tr("Save")))
            save();
        if (gui::sameLineButton(tr("Save as...")))
            saveAs();
        if (gui::sameLineButton(tr("Load")))
            requestAction(Pending::Load);
        if (!m_documentPath.empty())
        {
            const std::string docLabel = "(" + m_documentPath + ")";
            gui::sameLineIfFits(ImGui::CalcTextSize(docLabel.c_str()).x);
            ImGui::TextDisabled("%s", docLabel.c_str());
        }

        // --- строка 2: добавление узлов и вид ---
        ImGui::TextUnformatted(tr("Add:"));
        if (gui::sameLineButton(tr("Story scene")))
            m_canvas.addNodeAtViewCenter(m_graph, NodeType::Story);
        if (gui::sameLineButton(tr("Fork")))
            m_canvas.addNodeAtViewCenter(m_graph, NodeType::Choice);
        if (gui::sameLineButton(tr("Random table")))
            m_canvas.addNodeAtViewCenter(m_graph, NodeType::Random);
        if (gui::sameLineIfFits(ImGui::CalcTextSize(" | ").x))
            ImGui::TextUnformatted(" | ");
        if (gui::sameLineButton(tr("Fit view")))
            m_canvas.fitToContent();
        if (gui::sameLineButton(tr("Auto layout")))
        {
            ed::autoLayout(m_graph);
            m_canvas.fitToContent();
        }
        char zoomBuf[32];
        std::snprintf(zoomBuf, sizeof(zoomBuf), tr("Zoom %d%%"), static_cast<int>(m_canvas.zoom() * 100.f + 0.5f));
        gui::sameLineIfFits(ImGui::CalcTextSize(zoomBuf).x);
        ImGui::TextUnformatted(zoomBuf);
    }

    void EditorState::drawSceneTab()
    {
        Node *node = m_canvas.selected().empty() ? nullptr : m_graph.find(m_canvas.selected());
        if (!node)
        {
            ImGui::TextWrapped("%s", tr("Select a scene on the map to edit it.\n\n"
                               "Right-click the map to add scenes. Drag from the round port on the right "
                               "side of a scene onto another scene to link them."));
            return;
        }
        if (m_inspector.draw(m_graph, *node))
        {
            m_deleteTarget = node->id();
            m_openDeletePopup = true;
        }
    }

    void EditorState::drawScenarioTab()
    {
        ImGui::TextUnformatted(tr("Scenario title"));
        ed::inputWrappedTextStd("##scenario_title", m_graph.title, 1, 3);

        ImGui::TextUnformatted(tr("Description"));
        ed::inputMultilineStd("##scenario_description", m_graph.description, 5);

        ImGui::TextUnformatted(tr("Start scene"));
        NodeId start = m_graph.startId();
        if (ed::nodeCombo("##start", m_graph, start, NodeId{}) && !start.empty())
            m_graph.setStart(start);

        ImGui::SeparatorText(tr("Validation"));
        if (m_issues.empty())
        {
            ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.45f, 1.f), "%s", tr("No problems found. The scenario is playable."));
            return;
        }

        const bool playable = ScenarioGraph::isPlayable(m_issues);
        if (playable)
            ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.3f, 1.f), tr("Playable, but with %d warning(s)."),
                               static_cast<int>(m_issues.size()));
        else
            ImGui::TextColored(ImVec4(0.9f, 0.3f, 0.3f, 1.f), tr("Not playable: %d problem(s)."),
                               static_cast<int>(m_issues.size()));

        for (std::size_t i = 0; i < m_issues.size(); ++i)
        {
            const ValidationIssue &issue = m_issues[i];
            const bool isError = issue.severity == ValidationIssue::Severity::Error;
            ImGui::PushID(static_cast<int>(i));
            ImGui::PushStyleColor(ImGuiCol_Text, isError ? ImVec4(0.95f, 0.45f, 0.4f, 1.f)
                                                         : ImVec4(0.95f, 0.8f, 0.4f, 1.f));
            const std::string text = (isError ? "[!] " : "[?] ") + issue.message;
            if (ImGui::Selectable(text.c_str()) && !issue.node.empty())
            {
                if (const Node *node = m_graph.find(issue.node))
                {
                    m_canvas.select(issue.node);
                    m_canvas.focusOn(*node);
                    m_focusSceneTab = true;
                }
            }
            ImGui::PopStyleColor();
            ImGui::PopID();
        }
    }

    void EditorState::drawSidePanel(const ImVec2 &size)
    {
        ImGui::BeginChild("editor_side", size, true);
        if (ImGui::BeginTabBar("editor_tabs"))
        {
            const ImGuiTabItemFlags sceneFlags = m_focusSceneTab ? ImGuiTabItemFlags_SetSelected : 0;
            m_focusSceneTab = false;

            if (ImGui::BeginTabItem(tr("Scene"), nullptr, sceneFlags))
            {
                drawSceneTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(tr("Bestiary")))
            {
                if (const auto focus = m_bestiary.draw(m_graph, m_canvas.selected(), &context().roster))
                {
                    if (const Node *node = m_graph.find(*focus))
                    {
                        m_canvas.select(*focus);
                        m_canvas.focusOn(*node);
                    }
                }
                ImGui::EndTabItem();
            }
            const std::string scenarioLabel =
                m_issues.empty() ? std::string(tr("Scenario"))
                                 : std::string(tr("Scenario")) + " (" + std::to_string(m_issues.size()) + ")";
            if (ImGui::BeginTabItem((scenarioLabel + "###scenario_tab").c_str()))
            {
                drawScenarioTab();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::EndChild();
    }

    void EditorState::drawModals()
    {
        const ImVec2 center = ImGui::GetMainViewport()->GetCenter();

        // --- несохранённые изменения ---
        if (m_openUnsavedPopup)
        {
            ImGui::OpenPopup(tr("Unsaved changes"));
            m_openUnsavedPopup = false;
        }
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal(tr("Unsaved changes"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(tr("The scenario has unsaved changes."));

            if (canQuickSave())
                ImGui::TextDisabled(tr("Save will write to: %s"), m_documentPath.c_str());
            else
                ImGui::TextDisabled("%s", tr("Save will ask where to store the file (.dndsc)."));
            ImGui::Separator();

            if (ImGui::Button(tr("Save")))
            {
                ImGui::CloseCurrentPopup();
                const Pending action = m_pending;
                m_pending = Pending::None;
                if (save())
                    performAction(action);
            }
            ImGui::SameLine();
            if (ImGui::Button(tr("Discard")))
            {
                ImGui::CloseCurrentPopup();
                performAction(m_pending);
            }
            ImGui::SameLine();
            if (ImGui::Button(tr("Cancel")))
            {
                ImGui::CloseCurrentPopup();
                m_pending = Pending::None;
            }
            ImGui::EndPopup();
        }


        // --- удаление сцены ---
        if (m_openDeletePopup)
        {
            ImGui::OpenPopup(tr("Delete scene"));
            m_openDeletePopup = false;
        }
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal(tr("Delete scene"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            const Node *node = m_graph.find(m_deleteTarget);
            if (!node)
            {
                ImGui::CloseCurrentPopup();
            }
            else
            {
                ImGui::Text(tr("Delete scene \"%s\"?"), node->title.empty() ? node->id().c_str() : node->title.c_str());
                ImGui::TextUnformatted(tr("Links leading to it will be cleared."));
                ImGui::Separator();
                if (ImGui::Button(tr("Delete")))
                {
                    ed::removeNode(m_graph, m_deleteTarget);
                    m_canvas.clearSelection();
                    m_deleteTarget.clear();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(tr("Cancel")))
                    ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    void EditorState::drawUi()
    {
        applyAdaptiveScale();
        const ImGuiViewport *viewport = ImGui::GetMainViewport();

        ImGui::SetNextWindowPos(viewport->Pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(viewport->Size, ImGuiCond_Always);
        ImGui::Begin("Scenario Editor", nullptr,
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        drawToolbar();
        ImGui::Separator();

        m_issues = m_graph.validate();

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const float itemSpaceY = ImGui::GetStyle().ItemSpacing.y;
        const float statusHeight = ImGui::GetTextLineHeight() + itemSpaceY;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float maxSideWidth = std::max(120.f, avail.x - 100.f - spacing);
        const float sideWidth = std::clamp(std::max(avail.x * 0.34f, ImGui::GetFontSize() * 22.f),
                                           120.f, maxSideWidth);
        const float canvasWidth = std::max(std::floor(avail.x - sideWidth - spacing), 100.f);
        const float bodyHeight = std::max(std::floor(avail.y - statusHeight), 50.f);

        m_canvas.draw(m_graph, m_issues, ImVec2(canvasWidth, bodyHeight));

        NodeId deleteRequest;
        if (m_canvas.takeDeleteRequest(deleteRequest))
        {
            m_deleteTarget = deleteRequest;
            m_openDeletePopup = true;
        }

        ImGui::SameLine();
        drawSidePanel(ImVec2(sideWidth, bodyHeight));

        // --- строка состояния ---
        ImGui::Text(tr("%d scene(s)"), static_cast<int>(m_graph.size()));
        if (!m_status.empty())
        {
            ImGui::SameLine();
            ImGui::TextColored(m_statusIsError ? ImVec4(0.95f, 0.4f, 0.35f, 1.f) : ImVec4(0.6f, 0.85f, 0.6f, 1.f),
                               "  %s", m_status.c_str());
        }

        drawModals();
        if (m_autosave.hasNotice())
            gui::drawAutosaveToast(m_autosave.noticeText(), m_autosave.noticeRemainingSeconds());
        ImGui::End();
    }

} // namespace dnd::core
