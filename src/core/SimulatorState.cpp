#include "core/SimulatorState.hpp"

#include "core/Application.hpp"
#include "core/Icons.hpp"
#include "core/UiScale.hpp"
#include "entities/ItemPresets.hpp"
#include "gui/Widgets.hpp"
#include "gui/editor/EditorWidgets.hpp"
#include "scenario/CharacterSerializer.hpp"
#include "scenario/ChoiceNode.hpp"
#include "scenario/RandomNode.hpp"
#include "scenario/StoryNode.hpp"
#include "utils/FileDialog.hpp"

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Keyboard.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <utility>
#include <vector>
#include "core/Localization.hpp"

using dnd::core::i18n::tr;

namespace dnd::core
{
    using namespace dnd::scenario;
    namespace ed = dnd::gui::editor;

    namespace
    {
        const ImVec4 kMuted(0.65f, 0.65f, 0.65f, 1.f);
        const ImVec4 kAccent(0.95f, 0.80f, 0.35f, 1.f);
        const ImVec4 kBad(0.90f, 0.30f, 0.30f, 1.f);

        std::string sceneLabel(const ScenarioGraph &graph, const NodeId &id)
        {
            const Node *node = graph.find(id);
            if (!node)
                return id.empty() ? std::string(tr("(none)")) : std::string(tr("(missing) ")) + id;
            return node->title.empty() ? id : node->title;
        }

        std::string lootText(const Loot &loot)
        {
            std::string text;
            if (loot.gold > 0)
                text = std::to_string(loot.gold) + tr(" gp");
            for (const LootItem &item : loot.items)
            {
                if (item.quantity <= 0 || item.name.empty())
                    continue;
                if (!text.empty())
                    text += ", ";
                text += tr(item.name.c_str());
                if (item.quantity > 1)
                    text += " x" + std::to_string(item.quantity);
            }
            return text;
        }
    } // namespace

    // ------------------------------------------------------------------ жизненный цикл

    void SimulatorState::applyAdaptiveScale()
    {
        // Тот же масштаб, что и в Characters / Scenario Editor: настраивается в Options.
        applyUiScale(context().window.getSize(), context().config.uiScale);
    }

    void SimulatorState::onEnter()
    {
        m_previousScale = ImGui::GetIO().FontGlobalScale;
        applyAdaptiveScale();
        entities::registerRosterItems(context().roster);
        m_canvas.setReadOnly(true);
        m_canvas.fitToContent();
        m_autosave.reset(sessionSnapshot());
        setStatus(tr("Load a scenario (.dndsc) to start the session."), false);
        if (m_runner.hasScenario())
            setStatus(tr("Session in progress."), false);
    }

    void SimulatorState::onExit()
    {
        ImGui::GetIO().FontGlobalScale = m_previousScale;
    }

    std::string SimulatorState::sessionSnapshot()
    {
        return SessionSerializer::toJson(m_runner.exportSaveData(context().roster, m_combat.tracker())).dump();
    }

    void SimulatorState::update(sf::Time dt)
    {
        const AppConfig &cfg = context().config;
        if (!m_autosave.step(dt, cfg.autosaveEnabled, cfg.autosaveIntervalMinutes))
            return;

        if (!m_runner.hasScenario() && context().roster.empty())
            return;

        const std::string current = sessionSnapshot();
        if (!m_autosave.needsSave(current))
            return;

        const std::filesystem::path target = !m_sessionPath.empty()
                                                 ? std::filesystem::u8path(m_sessionPath)
                                                 : autosaveFilePath(cfg, "autosave_session.dndsav");
        std::string err;
        if (m_runner.saveSessionToFile(target, context().roster, m_combat.tracker(), &err))
        {
            m_autosave.markAutosaved(current, std::string(tr("Auto-saved: ")) + target.filename().u8string());
            setStatus(std::string(tr("Auto-saved: ")) + target.u8string(), false);
        }
        else
        {
            setStatus(std::string(tr("Auto-save failed: ")) + err, true);
        }
    }

    void SimulatorState::handleEvent(const sf::Event &event)
    {
        if (event.type != sf::Event::KeyPressed || event.key.code != sf::Keyboard::Escape)
            return;
        if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
            return;
        if (m_canvas.isInteracting())
        {
            m_canvas.cancelInteraction();
            return;
        }
        context().states.requestPop();
    }

    void SimulatorState::setStatus(std::string text, bool error)
    {
        m_status = std::move(text);
        m_statusIsError = error;
    }

    void SimulatorState::flushCombatEvents()
    {
        m_runner.appendEvents(m_combat.takeEvents());
    }

    // ------------------------------------------------------------------ интерфейс

    void SimulatorState::drawToolbar()
    {
        // --- строка 1: файлы ---
        if (gui::texturedButton(context().resources, "simulator_back", tr("Back"), ImVec2(0.f, 0.f), icons::kArrowLeft))
            context().states.requestPop();
        if (gui::sameLineButton(tr("Load scenario")))
            openScenario();
        if (gui::sameLineButton(tr("Load party")))
            openParty();
        if (gui::sameLineButton(tr("Save session")))
            saveSession();
        if (gui::sameLineButton(tr("Load session")))
            openSession();

        // --- строка 2: управление сессией и картой ---
        ImGui::BeginDisabled(!m_runner.hasScenario());
        if (gui::wrappedButton(tr("Restart")))
        {
            m_runner.restartScenario();
            setStatus(tr("Scenario restarted."), false);
        }
        if (gui::sameLineIfFits(ImGui::CalcTextSize(" | ").x))
            ImGui::TextUnformatted(" | ");
        if (gui::sameLineButton(tr("Fit view")))
            m_canvas.fitToContent();
        if (gui::sameLineButton(tr("Focus party")))
        {
            if (const Node *node = m_runner.currentNode())
                m_canvas.focusOn(*node);
        }
        ImGui::EndDisabled();
        char zoomBuf[32];
        std::snprintf(zoomBuf, sizeof(zoomBuf), tr("Zoom %d%%"), static_cast<int>(m_canvas.zoom() * 100.f + 0.5f));
        gui::sameLineIfFits(ImGui::CalcTextSize(zoomBuf).x);
        ImGui::TextUnformatted(zoomBuf);
    }

    void SimulatorState::drawLog()
    {
        const auto &log = m_runner.eventLog();
        ImGui::TextUnformatted(tr("Session log"));
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("Clear log")))
            m_runner.clearLog();

        const float inputHeight = ImGui::GetFrameHeightWithSpacing();
        const float logBoxHeight = std::max(std::floor(ImGui::GetContentRegionAvail().y - inputHeight), 1.f);
        ImGui::BeginChild("session_log", ImVec2(0.f, logBoxHeight), true);
        for (std::size_t i = 0; i < log.size(); ++i)
            ImGui::TextWrapped(tr("%zu. %s"), i + 1, log[i].c_str());
        if (log.size() != m_logShown)
        {
            ImGui::SetScrollHereY(1.f);
            m_logShown = log.size();
        }
        ImGui::EndChild();

        const float buttonWidth = ImGui::CalcTextSize(tr("Add note")).x + ImGui::GetStyle().FramePadding.x * 2.f;
        const float inputWidth = std::max(40.f, ImGui::GetContentRegionAvail().x - buttonWidth -
                                                    ImGui::GetStyle().ItemSpacing.x);
        ImGui::SetNextItemWidth(inputWidth);
        const bool submitted = ed::inputTextStd("##note", m_note, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ImGui::Button(tr("Add note")) || submitted)
        {
            if (!m_note.empty())
                m_runner.logEvent(std::string(tr("Note: ")) + m_note);
            m_note.clear();
        }
    }

    void SimulatorState::drawMapAndLog(const ImVec2 &size)
    {
        ImGui::BeginGroup();
        const float itemSpaceY = ImGui::GetStyle().ItemSpacing.y;
        const float desiredLogHeight = std::max(size.y * 0.3f, std::min(size.y * 0.45f, ImGui::GetFontSize() * 9.f));
        const float mapHeight = std::max(std::floor(size.y - desiredLogHeight - itemSpaceY), 60.f);

        m_canvas.setActiveNode(m_runner.currentNodeId());
        static const std::vector<ValidationIssue> kNoIssues;
        if (m_runner.hasScenario())
        {
            m_canvas.draw(m_runner.graph(), kNoIssues, ImVec2(size.x, mapHeight));
        }
        else
        {
            ImGui::BeginChild("map_placeholder", ImVec2(size.x, mapHeight), true);
            ImGui::TextWrapped("%s", tr("No scenario loaded. Press \"Load scenario\" to pick a .dndsc file."));
            ImGui::EndChild();
        }

        const float actualLogHeight = std::max(std::floor(size.y - mapHeight - itemSpaceY), 1.f);
        ImGui::BeginChild("log_area", ImVec2(size.x, actualLogHeight), false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        drawLog();
        ImGui::EndChild();
        ImGui::EndGroup();
    }

    void SimulatorState::drawLootBlock(const Node &node)
    {
        if (!node.loot)
            return;
        const std::string summary = lootText(*node.loot);
        if (summary.empty())
            return;

        ImGui::SeparatorText(tr("Loot"));
        ImGui::TextColored(kAccent, "%s", summary.c_str());

        entities::Roster &roster = context().roster;
        std::vector<int> heroes;
        for (std::size_t i = 0; i < roster.size(); ++i)
            if (roster.at(i).side == entities::Side::Player)
                heroes.push_back(static_cast<int>(i));
        if (heroes.empty())
        {
            ImGui::TextColored(kMuted, "%s", tr("No heroes in the party."));
            return;
        }
        if (std::find(heroes.begin(), heroes.end(), m_lootTarget) == heroes.end())
            m_lootTarget = heroes.front();

        const std::string preview = gui::characterLabel(roster.at(static_cast<std::size_t>(m_lootTarget)).character);
        ImGui::SetNextItemWidth(std::min(ImGui::GetFontSize() * 14.f, ImGui::GetContentRegionAvail().x));
        if (ImGui::BeginCombo("##loot_hero", preview.c_str()))
        {
            for (int idx : heroes)
            {
                ImGui::PushID(idx);
                if (ImGui::Selectable(gui::characterLabel(roster.at(static_cast<std::size_t>(idx)).character).c_str(),
                                      idx == m_lootTarget))
                    m_lootTarget = idx;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (gui::sameLineButton(tr("Give loot to hero")))
        {
            const entities::LootResult got = m_runner.giveCurrentNodeLoot(roster, static_cast<std::size_t>(m_lootTarget));
            setStatus(std::string(tr("Given")) + " " + std::to_string(got.gold) + " " + tr("gp and") + " " + std::to_string(got.itemUnits) + " " + tr("item(s)."),
                      false);
        }
    }

    void SimulatorState::drawNavigation(const Node &node)
    {
        ImGui::SeparatorText(tr("Next"));
        const ScenarioGraph &graph = m_runner.graph();

        switch (node.type())
        {
        case NodeType::Story:
        {
            const auto &story = static_cast<const StoryNode &>(node);
            if (story.isEnding())
            {
                ImGui::TextColored(kMuted, "%s", tr("This is the end of the story branch."));
            }
            else
            {
                const std::string label = std::string(tr("Next scene -> ")) + sceneLabel(graph, story.next());
                if (gui::wrappedButton(label.c_str()))
                    m_runner.advanceStory();
            }
            break;
        }
        case NodeType::Choice:
        {
            const auto &choice = static_cast<const ChoiceNode &>(node);
            ImGui::TextColored(kMuted, "%s", tr("Choose where the party goes:"));
            std::size_t picked = choice.choices().size();
            for (std::size_t i = 0; i < choice.choices().size(); ++i)
            {
                const Choice &c = choice.choices()[i];
                const std::string label = std::to_string(i + 1) + ". " + (c.label.empty() ? std::string(tr("(no text)")) : c.label) +
                                          " -> " + sceneLabel(graph, c.target);
                ImGui::PushID(static_cast<int>(i));
                ImGui::BeginDisabled(c.target.empty() || !graph.contains(c.target));
                if (gui::wrappedButton(label.c_str()))
                    picked = i;
                ImGui::EndDisabled();
                ImGui::PopID();
            }
            if (picked < choice.choices().size())
                m_runner.chooseOption(picked);
            break;
        }
        case NodeType::Random:
        {
            const auto &random = static_cast<const RandomNode &>(node);
            ImGui::Text(tr("Roll table (d%d):"), random.diceSides());
            for (const RollTableEntry &e : random.entries())
            {
                if (e.minRoll == e.maxRoll)
                    ImGui::BulletText("%d: %s -> %s", e.minRoll, e.label.c_str(), sceneLabel(graph, e.target).c_str());
                else
                    ImGui::BulletText("%d-%d: %s -> %s", e.minRoll, e.maxRoll, e.label.c_str(),
                                      sceneLabel(graph, e.target).c_str());
            }
            if (gui::wrappedButton(tr("Roll & go")))
                m_runner.rollRandomEncounter(m_rng, true);
            if (gui::sameLineButton(tr("Roll only")))
                m_runner.rollRandomEncounter(m_rng, false);

            if (const auto &last = m_runner.lastRollResult())
            {
                ImGui::TextColored(kAccent, tr("Rolled %d (d%d): %s"), last->roll, last->diceSides, last->label.c_str());
                if (!last->next.empty() && graph.contains(last->next))
                {
                    const std::string go = std::string(tr("Go to ")) + sceneLabel(graph, last->next);
                    if (gui::wrappedButton(go.c_str()))
                        m_runner.followLastRoll();
                }
            }
            break;
        }
        }
    }

    void SimulatorState::drawSceneTab()
    {
        if (!m_runner.hasScenario())
        {
            ImGui::TextWrapped("%s", tr("Load a scenario to begin."));
            return;
        }
        const ScenarioGraph &graph = m_runner.graph();

        // --- принудительный переход: выбранный на карте узел или любой из списка ---
        const NodeId &selected = m_canvas.selected();
        if (!selected.empty() && selected != m_runner.currentNodeId() && graph.contains(selected))
        {
            ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
            ImGui::TextWrapped(tr("Selected on map: %s"), sceneLabel(graph, selected).c_str());
            ImGui::PopStyleColor();
            const std::string label = std::string(tr("Force jump to")) + " \"" + sceneLabel(graph, selected) + "\"";
            if (gui::sameLineButton(label.c_str(), true))
                m_runner.moveToNode(selected, tr("DM override"));
        }
        NodeId jump;
        if (ed::nodeCombo(tr("Jump to any scene"), graph, jump, m_runner.currentNodeId()) && !jump.empty())
            m_runner.moveToNode(jump, tr("DM override"));

        const Node *node = m_runner.currentNode();
        if (!node)
        {
            ImGui::TextColored(kBad, "%s", tr("The party is not in any scene. Use \"Restart\" or jump to a scene."));
            return;
        }

        ImGui::SeparatorText(tr("Current scene"));
        ImGui::TextColored(kAccent, "%s", node->title.empty() ? node->id().c_str() : node->title.c_str());
        ImGui::SameLine();
        ImGui::TextColored(kMuted, "[%s]  %s", node->id().c_str(), ed::nodeTypeLabel(node->type()));

        if (!node->situation.empty())
        {
            ImGui::SeparatorText(tr("Situation"));
            ImGui::TextWrapped("%s", node->situation.c_str());
        }

        if (node->check)
        {
            const CheckDefinition &c = *node->check;
            ImGui::SeparatorText(tr("Challenge"));
            ImGui::TextWrapped(tr("%s %s%s%s, DC %d"), c.type == CheckType::SavingThrow ? tr("Saving throw") : tr("Skill check"),
                               tr(entities::fullName(c.ability)), c.skill.empty() ? "" : " / ", c.skill.c_str(), c.dc);
            if (gui::sameLineButton(tr("Open in Combat tab"), true))
                m_focusTab = 2;
        }

        drawLootBlock(*node);

        if (!node->enemyIds.empty())
        {
            ImGui::SeparatorText(tr("Foes"));
            for (const std::string &id : node->enemyIds)
            {
                const EnemyTemplate *tpl = graph.findEnemy(id);
                ImGui::BulletText("%s", tpl ? tpl->name.c_str() : (id + tr(" (missing)")).c_str());
            }
            if (gui::wrappedButton(tr("Load foes into combat tracker")))
            {
                const std::size_t n = m_combat.tracker().loadNodeEnemies(context().roster, graph, *node, &m_rng, false);
                m_runner.logEvent(std::string(tr("Loaded")) + " " + std::to_string(n) + " " + tr("enemy(ies) from the scene."));
                m_focusTab = 2;
            }
        }

        drawNavigation(*node);
    }

    void SimulatorState::drawRightPanel(const ImVec2 &size)
    {
        ImGui::BeginChild("sim_side", size, true);
        entities::Roster &roster = context().roster;

        m_combat.setSceneContext(m_runner.hasScenario() ? &m_runner.graph() : nullptr, m_runner.currentNode());

        if (ImGui::BeginTabBar("sim_tabs"))
        {
            auto flags = [&](int index)
            {
                return m_focusTab == index ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
            };

            if (ImGui::BeginTabItem(tr("Scene"), nullptr, flags(0)))
            {
                drawSceneTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(tr("DM Party Sheet"), nullptr, flags(1)))
            {
                const Node *node = m_runner.currentNode();
                m_dmSheet.setLoot(node && node->loot ? &*node->loot : nullptr);
                const int open = m_dmSheet.draw(roster, context().resources);
                const int recipient = m_dmSheet.takeLootRecipient();
                if (recipient >= 0 && static_cast<std::size_t>(recipient) < roster.size())
                    m_runner.logEvent(std::string(tr("Loot given to ")) + roster.at(static_cast<std::size_t>(recipient)).character.name +
                                      ".");
                if (open >= 0)
                {
                    m_sheet.select(open);
                    m_focusTab = 3;
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(tr("Combat & Checks"), nullptr, flags(2)))
            {
                const int open = m_combat.draw(roster, m_rng);
                if (open >= 0)
                {
                    m_sheet.select(open);
                    m_focusTab = 3;
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(tr("Character Sheet"), nullptr, flags(3)))
            {
                m_sheet.draw(roster);
                ImGui::EndTabItem();
            }
            m_focusTab = -1;
            ImGui::EndTabBar();
        }
        flushCombatEvents();
        ImGui::EndChild();
    }

    void SimulatorState::openScenario()
    {
        namespace fs = std::filesystem;
        const utils::FileDialogResult picked =
            utils::openFileDialog(utils::kScenarioFile, utils::dialogStartDir(fs::u8path(m_scenarioPath)));
        if (!picked.error.empty())
            setStatus(std::string(tr("File dialog failed: ")) + picked.error, true);
        if (!picked.path)
            return;

        std::string err;
        if (m_runner.loadScenario(*picked.path, &err))
        {
            m_scenarioPath = picked.path->u8string();
            m_canvas.clearSelection();
            m_canvas.fitToContent();
            m_combat.tracker().clear();
            m_autosave.reset(sessionSnapshot());
            setStatus(std::string(tr("Scenario loaded: ")) + m_scenarioPath, false);
        }
        else
            setStatus(std::string(tr("Load failed: ")) + err, true);
    }

    void SimulatorState::openParty()
    {
        namespace fs = std::filesystem;
        const utils::FileDialogResult picked =
            utils::openFileDialog(utils::kPartyFile, utils::dialogStartDir(fs::u8path(m_partyPath)));
        if (!picked.error.empty())
            setStatus(std::string(tr("File dialog failed: ")) + picked.error, true);
        if (!picked.path)
            return;

        entities::Roster loaded;
        std::string err;
        if (scenario::CharacterSerializer::loadRosterFromFile(*picked.path, loaded, &err))
        {
            context().roster = std::move(loaded);
            entities::registerRosterItems(context().roster);
            m_partyPath = picked.path->u8string();
            m_combat.tracker().clear();
            m_sheet.select(0);
            m_autosave.reset(sessionSnapshot());
            setStatus(std::string(tr("Party loaded: ")) + m_partyPath, false);
        }
        else
            setStatus(std::string(tr("Load failed: ")) + err, true);
    }

    void SimulatorState::saveSession()
    {
        namespace fs = std::filesystem;
        const fs::path last = fs::u8path(m_sessionPath);
        const std::string name = m_sessionPath.empty() ? std::string("session") : last.stem().u8string();
        const utils::FileDialogResult picked =
            utils::saveFileDialog(utils::kSessionFile, utils::dialogStartDir(last), name);
        if (!picked.error.empty())
            setStatus(std::string(tr("File dialog failed: ")) + picked.error, true);
        if (!picked.path)
            return;

        std::string err;
        if (m_runner.saveSessionToFile(*picked.path, context().roster, m_combat.tracker(), &err))
        {
            m_sessionPath = picked.path->u8string();
            m_autosave.markSaved(sessionSnapshot());
            setStatus(std::string(tr("Session saved: ")) + m_sessionPath, false);
        }
        else
            setStatus(std::string(tr("Save failed: ")) + err, true);
    }

    void SimulatorState::openSession()
    {
        namespace fs = std::filesystem;
        const utils::FileDialogResult picked =
            utils::openFileDialog(utils::kSessionFile, utils::dialogStartDir(fs::u8path(m_sessionPath)));
        if (!picked.error.empty())
            setStatus(std::string(tr("File dialog failed: ")) + picked.error, true);
        if (!picked.path)
            return;

        std::string err;
        if (m_runner.loadSessionFromFile(*picked.path, context().roster, m_combat.tracker(), &err))
        {
            entities::registerRosterItems(context().roster);
            m_sessionPath = picked.path->u8string();
            if (!m_runner.scenarioPath().empty())
                m_scenarioPath = m_runner.scenarioPath();
            m_canvas.clearSelection();
            m_canvas.fitToContent();
            m_autosave.reset(sessionSnapshot());
            setStatus(std::string(tr("Session loaded: ")) + m_sessionPath, false);
        }
        else
            setStatus(std::string(tr("Load failed: ")) + err, true);
    }

    void SimulatorState::drawUi()
    {
        applyAdaptiveScale();
        const ImGuiViewport *viewport = ImGui::GetMainViewport();

        ImGui::SetNextWindowPos(viewport->Pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(viewport->Size, ImGuiCond_Always);
        ImGui::Begin("Game Simulator", nullptr,
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        drawToolbar();
        ImGui::Separator();

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const float itemSpaceY = ImGui::GetStyle().ItemSpacing.y;
        const float statusHeight = ImGui::GetTextLineHeight() + itemSpaceY;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float bodyHeight = std::max(std::floor(avail.y - statusHeight), 50.f);
        const float maxRightWidth = std::max(120.f, avail.x - 100.f - spacing);
        const float rightWidth = std::clamp(std::max(avail.x * 0.55f, ImGui::GetFontSize() * 22.f),
                                            120.f, maxRightWidth);
        const float leftWidth = std::max(std::floor(avail.x - rightWidth - spacing), 100.f);

        drawMapAndLog(ImVec2(leftWidth, bodyHeight));
        ImGui::SameLine();
        drawRightPanel(ImVec2(rightWidth, bodyHeight));

        // --- строка состояния (как в Scenario Editor) ---
        if (m_runner.hasScenario())
            ImGui::Text(tr("%d scene(s)"), static_cast<int>(m_runner.graph().size()));
        else
            ImGui::TextDisabled("%s", tr("No scenario"));
        if (!m_status.empty())
        {
            ImGui::SameLine();
            ImGui::TextColored(m_statusIsError ? ImVec4(0.95f, 0.4f, 0.35f, 1.f) : ImVec4(0.6f, 0.85f, 0.6f, 1.f),
                               "  %s", m_status.c_str());
        }

        if (m_autosave.hasNotice())
            gui::drawAutosaveToast(m_autosave.noticeText(), m_autosave.noticeRemainingSeconds());

        ImGui::End();
    }

} // namespace dnd::core
