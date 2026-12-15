#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "combat/CheckResolver.hpp"
#include "core/AutosaveTimer.hpp"
#include "core/Localization.hpp"
#include "core/SettingsSerializer.hpp"
#include "core/Theme.hpp"
#include "core/UiScale.hpp"
#include "gui/editor/EditorOps.hpp"
#include "gui/editor/EditorWidgets.hpp"
#include "scenario/ChoiceNode.hpp"
#include "scenario/RandomNode.hpp"
#include "scenario/ScenarioGraph.hpp"
#include "scenario/StoryNode.hpp"
#include "simulator/SessionRunner.hpp"
#include "utils/ExecutablePath.hpp"
#include "utils/FileManager.hpp"
#include "utils/Random.hpp"

#include <imgui.h>

#include <filesystem>
#include <fstream>
#include <string>

using namespace dnd::scenario;
using namespace dnd::gui::editor;

namespace
{
    /// start(Story) -> fork(Choice) -> {a, b}(Story), roll(Random) отдельно.
    struct Fixture
    {
        ScenarioGraph graph;
        Fixture()
        {
            createNode(graph, NodeType::Story, {0.f, 0.f});   // story_1 (стартовый)
            createNode(graph, NodeType::Choice, {300.f, 0.f}); // choice_2
            createNode(graph, NodeType::Story, {600.f, 0.f});  // story_3
            createNode(graph, NodeType::Random, {600.f, 200.f}); // random_4
        }
        NodeId id(std::size_t i) const { return graph.order().at(i); }
    };
} // namespace

TEST_CASE("Editor: createNode задаёт тип, позицию и делает первый узел стартовым", "[editor]")
{
    Fixture f;
    CHECK(f.graph.size() == 4);
    CHECK(f.graph.startId() == f.id(0));
    CHECK(f.graph.at(f.id(1)).type() == NodeType::Choice);
    CHECK(f.graph.at(f.id(1)).position.x == 300.f);
    CHECK(f.graph.at(f.id(3)).type() == NodeType::Random);
}

TEST_CASE("Editor: connect создаёт связь по типу исходного узла", "[editor]")
{
    Fixture f;

    // Story: заменяет next.
    REQUIRE(connect(f.graph, f.id(0), f.id(1)));
    CHECK(static_cast<StoryNode &>(f.graph.at(f.id(0))).next() == f.id(1));
    REQUIRE(connect(f.graph, f.id(0), f.id(2)));
    CHECK(static_cast<StoryNode &>(f.graph.at(f.id(0))).next() == f.id(2));

    // Choice: каждый вызов добавляет вариант.
    REQUIRE(connect(f.graph, f.id(1), f.id(2)));
    REQUIRE(connect(f.graph, f.id(1), f.id(3)));
    CHECK(static_cast<ChoiceNode &>(f.graph.at(f.id(1))).choices().size() == 2);

    // Random: новые строки занимают следующие свободные значения кубика.
    auto &random = static_cast<RandomNode &>(f.graph.at(f.id(3)));
    random.setDiceSides(6);
    REQUIRE(connect(f.graph, f.id(3), f.id(0)));
    REQUIRE(connect(f.graph, f.id(3), f.id(2)));
    REQUIRE(random.entries().size() == 2);
    CHECK(random.entries()[0].minRoll == 1);
    CHECK(random.entries()[1].minRoll == 2);
}

TEST_CASE("Editor: connect отклоняет петли и несуществующие узлы", "[editor]")
{
    Fixture f;
    CHECK_FALSE(connect(f.graph, f.id(0), f.id(0)));
    CHECK_FALSE(connect(f.graph, f.id(0), "missing"));
    CHECK_FALSE(connect(f.graph, "missing", f.id(0)));
}

TEST_CASE("Editor: collectLinks и disconnect", "[editor]")
{
    Fixture f;
    connect(f.graph, f.id(0), f.id(1));
    connect(f.graph, f.id(1), f.id(2));
    connect(f.graph, f.id(1), f.id(3));
    auto &random = static_cast<RandomNode &>(f.graph.at(f.id(3)));
    random.setDiceSides(6);
    connect(f.graph, f.id(3), f.id(0));
    random.setFallbackTarget(f.id(1));

    auto links = collectLinks(f.graph);
    REQUIRE(links.size() == 5);
    CHECK(links[0].kind == Link::Kind::Story);
    CHECK(links[1].kind == Link::Kind::Choice);
    CHECK(links[3].kind == Link::Kind::Random);
    CHECK(links[3].label == "1");
    CHECK(links[4].kind == Link::Kind::RandomFallback);

    // Отключение обнуляет цель, но сохраняет вариант / строку таблицы.
    REQUIRE(disconnect(f.graph, links[1]));
    CHECK(static_cast<ChoiceNode &>(f.graph.at(f.id(1))).choices().size() == 2);
    CHECK(static_cast<ChoiceNode &>(f.graph.at(f.id(1))).choices()[0].target.empty());
    REQUIRE(disconnect(f.graph, links[4]));
    CHECK(random.fallbackTarget().empty());
    CHECK(collectLinks(f.graph).size() == 3);
}

TEST_CASE("Editor: removeNode переназначает старт", "[editor]")
{
    Fixture f;
    const NodeId start = f.id(0);
    REQUIRE(removeNode(f.graph, start));
    CHECK(f.graph.size() == 3);
    CHECK(f.graph.startId() == f.id(0)); // первый из оставшихся
    CHECK_FALSE(removeNode(f.graph, "missing"));
}

TEST_CASE("Editor: покрытие таблицы случайных встреч", "[editor]")
{
    RandomNode node("r");
    node.setDiceSides(6);
    CHECK(nextFreeRoll(node) == 1);

    node.addEntry(1, 2, "ambush", "a");
    node.addEntry(2, 3, "traveller", "b"); // 2 перекрывается
    CHECK(nextFreeRoll(node) == 4);

    const RollCoverage c = rollCoverage(node);
    CHECK(c.covered == 3);
    CHECK(c.overlapping == 1);

    node.addEntry(4, 6, "camp", "c");
    CHECK(nextFreeRoll(node) == 6); // таблица заполнена: берём последнее значение
    CHECK(rollCoverage(node).covered == 6);
}

TEST_CASE("Editor: бестиарий — id, привязка и удаление", "[editor]")
{
    Fixture f;
    f.graph.addEnemy({makeEnemyId(f.graph, "Goblin Archer"), "Goblin Archer", 13, 7, 7, 2});
    CHECK(f.graph.enemies[0].id == "goblin_archer");
    CHECK(makeEnemyId(f.graph, "Goblin Archer") == "goblin_archer_2");
    CHECK(makeEnemyId(f.graph, "Гоблин") == "enemy"); // не-ASCII имя

    REQUIRE(attachEnemy(f.graph, f.id(0), "goblin_archer"));
    CHECK_FALSE(attachEnemy(f.graph, f.id(0), "goblin_archer")); // без дублей
    CHECK_FALSE(attachEnemy(f.graph, f.id(0), "dragon"));        // нет в бестиарии
    REQUIRE(attachEnemy(f.graph, f.id(2), "goblin_archer"));
    CHECK(enemyUsageCount(f.graph, "goblin_archer") == 2);

    REQUIRE(removeEnemyEverywhere(f.graph, "goblin_archer"));
    CHECK(f.graph.enemies.empty());
    CHECK(f.graph.at(f.id(0)).enemyIds.empty());
    CHECK(f.graph.at(f.id(2)).enemyIds.empty());
}

TEST_CASE("Editor: autoLayout раскладывает узлы по слоям от стартового", "[editor]")
{
    Fixture f;
    connect(f.graph, f.id(0), f.id(1));
    connect(f.graph, f.id(1), f.id(2));
    // random_4 недостижим от старта.
    autoLayout(f.graph);

    const float x0 = f.graph.at(f.id(0)).position.x;
    const float x1 = f.graph.at(f.id(1)).position.x;
    const float x2 = f.graph.at(f.id(2)).position.x;
    const float x3 = f.graph.at(f.id(3)).position.x;
    CHECK(x0 == 0.f);
    CHECK(x1 > x0);
    CHECK(x2 > x1);
    CHECK(x3 > x2); // недостижимые — в отдельной колонке справа
}

TEST_CASE("Editor: пересчёт параметров монстра от класса, уровня и снаряжения", "[editor][bestiary]")
{
    EnemyTemplate enemy;
    enemy.id = "paladin_npc";
    enemy.name = "Fallen Paladin";
    enemy.characterClass = dnd::entities::CharacterClass::Paladin; // d10
    enemy.level = 3;
    enemy.abilities = dnd::entities::AbilityScores(16, 12, 14, 10, 12, 16); // ЛОВ +1, ТЕЛ +2
    const auto armorIdx = enemy.inventory.add(
        dnd::entities::Item::makeArmor("Chain Mail", {dnd::entities::ArmorCategory::Heavy, 16, 13, true}, 55.0));
    enemy.inventory.equip(armorIdx);
    const auto shieldIdx = enemy.inventory.add(dnd::entities::Item::makeShield("Shield", 2, 6.0));
    enemy.inventory.equip(shieldIdx);

    enemy.recalculateStats();
    CHECK(enemy.armorClass == 18); // кольчуга 16 + щит 2
    CHECK(enemy.maxHp == 12 + 2 * 8);
    CHECK(enemy.currentHp == enemy.maxHp);
    CHECK(enemy.initiativeBonus == 1);
}

TEST_CASE("ExecutablePath: пути сохранения рассчитываются относительно каталога бинарника", "[utils][paths]")
{
    namespace fs = std::filesystem;

    struct CurrentPathGuard
    {
        fs::path original = fs::current_path();
        ~CurrentPathGuard()
        {
            std::error_code ec;
            fs::current_path(original, ec);
        }
    } guard;

    std::error_code ec;
    const fs::path tempDir = fs::temp_directory_path(ec);
    if (!ec && fs::is_directory(tempDir, ec))
        fs::current_path(tempDir, ec);

    const fs::path &exeDir = dnd::utils::executableDir();
    REQUIRE_FALSE(exeDir.empty());
    CHECK(exeDir.is_absolute());
    CHECK(fs::is_directory(exeDir));

#ifdef _WIN32
    constexpr const char *kTestBinary = "dnd_tests.exe";
#else
    constexpr const char *kTestBinary = "dnd_tests";
#endif
    CHECK(fs::exists(exeDir / kTestBinary));

    CHECK(dnd::utils::executableRelativePath("") == exeDir);
    CHECK(dnd::utils::executableRelativePath("party.dndch") == exeDir / "party.dndch");
    CHECK(dnd::utils::executableRelativePath("new_scenario.dndsc") == exeDir / "new_scenario.dndsc");

    const fs::path absTarget = exeDir / "custom" / "file.dndsc";
    CHECK(dnd::utils::executableRelativePath(absTarget) == absTarget);

#ifndef __APPLE__
    CHECK(dnd::utils::userDataDir() == exeDir);
    CHECK(dnd::utils::resourceDir() == exeDir);
#endif
    CHECK(dnd::utils::userDataRelativePath("party.dndch") == dnd::utils::userDataDir() / "party.dndch");
}

TEST_CASE("FileManager: выбор действия для файла, папки и создание отсутствующего каталога", "[utils][file_manager]")
{
    namespace fs = std::filesystem;

    struct TempDirGuard
    {
        fs::path root;
        explicit TempDirGuard(fs::path p) : root(std::move(p)) {}
        ~TempDirGuard()
        {
            std::error_code ec;
            fs::remove_all(root, ec);
        }
    };

    std::error_code ec;
    const fs::path tempRoot = fs::temp_directory_path(ec) / "dnd_project_file_manager_test";
    REQUIRE_FALSE(ec);
    fs::remove_all(tempRoot, ec);
    REQUIRE(fs::create_directories(tempRoot, ec));
    TempDirGuard guard(tempRoot);

    CHECK(std::string(dnd::utils::fileManagerName()).size() > 0);
    CHECK(std::string(dnd::utils::openInFileManagerLabel()).size() > 0);

    std::string err;
    CHECK_FALSE(dnd::utils::resolveFileManagerLaunch(fs::path{}, &err).has_value());
    CHECK_FALSE(err.empty());

    // Существующая папка -> OpenDirectory.
    err.clear();
    const auto dirLaunch = dnd::utils::resolveFileManagerLaunch(tempRoot, &err, false);
    REQUIRE(dirLaunch.has_value());
    CHECK(dirLaunch->action == dnd::utils::FileManagerAction::OpenDirectory);
    CHECK(dirLaunch->target.is_absolute());
    CHECK(err.empty());

    // Существующий файл -> RevealFile.
    const fs::path sampleFile = tempRoot / "party.dndch";
    {
        std::ofstream out(sampleFile);
        out << "{}";
    }
    REQUIRE(fs::is_regular_file(sampleFile));
    const auto fileLaunch = dnd::utils::resolveFileManagerLaunch(sampleFile, &err, false);
    REQUIRE(fileLaunch.has_value());
    CHECK(fileLaunch->action == dnd::utils::FileManagerAction::RevealFile);
    CHECK(fileLaunch->target.filename() == "party.dndch");

    // Отсутствующий каталог без createDirIfMissing -> ошибка и без запуска диспетчера.
    const fs::path missingDir = tempRoot / "campaigns" / "nested";
    CHECK_FALSE(dnd::utils::resolveFileManagerLaunch(missingDir, &err, false).has_value());
    CHECK_FALSE(err.empty());
    CHECK_FALSE(dnd::utils::openInFileManager(missingDir, &err, false));
    CHECK_FALSE(err.empty());
    CHECK_FALSE(fs::exists(missingDir));

    // С createDirIfMissing = true каталог создаётся.
    err.clear();
    const auto createdLaunch = dnd::utils::resolveFileManagerLaunch(missingDir, &err, true);
    REQUIRE(createdLaunch.has_value());
    CHECK(createdLaunch->action == dnd::utils::FileManagerAction::OpenDirectory);
    CHECK(fs::is_directory(missingDir));

    // Подбор цели для последнего файла.
    CHECK(dnd::utils::resolveSaveLocationTarget(sampleFile) == sampleFile);
    CHECK(dnd::utils::resolveSaveLocationTarget(tempRoot / "deleted.dndsc") == tempRoot);
    CHECK(dnd::utils::resolveSaveLocationTarget(fs::path{}) == dnd::utils::userDataDir());
}

TEST_CASE("AutosaveTimer и SettingsSerializer: настройка произвольного интервала и срабатывание", "[core][autosave]")
{
    namespace fs = std::filesystem;

    struct TempDirGuard
    {
        fs::path root;
        explicit TempDirGuard(fs::path p) : root(std::move(p)) {}
        ~TempDirGuard()
        {
            std::error_code ec;
            fs::remove_all(root, ec);
        }
    };

    std::error_code ec;
    const fs::path tempRoot = fs::temp_directory_path(ec) / "dnd_project_autosave_test";
    REQUIRE_FALSE(ec);
    fs::remove_all(tempRoot, ec);
    REQUIRE(fs::create_directories(tempRoot, ec));
    TempDirGuard guard(tempRoot);

    dnd::core::AutosaveTimer timer;
    timer.reset("v1");
    CHECK_FALSE(timer.needsSave("v1"));
    CHECK(timer.needsSave("v2"));

    // Когда автосохранение выключено, время сбрасывается и триггер не срабатывает.
    CHECK_FALSE(timer.step(sf::seconds(12.f), false, 5));
    CHECK(timer.elapsed() == sf::Time::Zero);

    // Произвольный интервал (например, 3 минуты = 180 секунд).
    CHECK_FALSE(timer.step(sf::seconds(120.f), true, 3));
    CHECK_FALSE(timer.step(sf::seconds(59.f), true, 3));
    CHECK(timer.step(sf::seconds(1.5f), true, 3));
    CHECK(timer.elapsed().asSeconds() < 1.f);

    timer.markAutosaved("v2", "Auto-saved: party.dndch");
    CHECK_FALSE(timer.needsSave("v2"));
    CHECK(timer.elapsed() == sf::Time::Zero);
    REQUIRE(timer.hasNotice());
    CHECK(timer.noticeRemainingSeconds() == dnd::core::AutosaveTimer::kNoticeDurationSeconds);
    CHECK(timer.noticeText() == "Auto-saved: party.dndch");

    // Уведомление держится kNoticeDurationSeconds (4 секунды), затем исчезает.
    CHECK_FALSE(timer.step(sf::seconds(dnd::core::AutosaveTimer::kNoticeDurationSeconds - 0.5f), true, 3));
    CHECK(timer.hasNotice());
    CHECK_FALSE(timer.step(sf::seconds(0.6f), true, 3));
    CHECK_FALSE(timer.hasNotice());
    CHECK(timer.noticeText().empty());

    timer.markAutosaved("v3", "Auto-saved: party.dndch");
    REQUIRE(timer.hasNotice());
    timer.markSaved("v3");
    CHECK_FALSE(timer.hasNotice());

    dnd::core::AppConfig cfg;
    CHECK(dnd::core::autosaveFilePath(cfg, "autosave_party.dndch") ==
          dnd::utils::userDataDir() / "autosave_party.dndch");
    cfg.saveDir = tempRoot.u8string();
    CHECK(dnd::core::autosaveFilePath(cfg, "autosave_party.dndch") ==
          tempRoot / "autosave_party.dndch");

    cfg.autosaveEnabled = true;
    cfg.autosaveIntervalMinutes = 7;
    const fs::path settingsPath = tempRoot / "settings.json";
    std::string err;
    REQUIRE(dnd::core::SettingsSerializer::save(cfg, settingsPath, &err));

    dnd::core::AppConfig loaded;
    REQUIRE(dnd::core::SettingsSerializer::load(loaded, settingsPath, &err));
    CHECK(loaded.autosaveEnabled);
    CHECK(loaded.autosaveIntervalMinutes == 7);
}

TEST_CASE("Theme и UiScale: Press Start 2P откалиброван и плавно следует ползунку масштаба", "[core][font][scale]")
{
    struct ImGuiGuard
    {
        ImGuiContext *ctx = ImGui::CreateContext();
        ~ImGuiGuard()
        {
            if (ctx)
                ImGui::DestroyContext(ctx);
        }
    } guard;

    const std::filesystem::path assetsDir = dnd::utils::resourceDir() / "assets";
    REQUIRE(dnd::core::theme::loadFonts(assetsDir.string(), dnd::core::AppConfig::UiFont::Alegreya));
    REQUIRE(ImGui::GetIO().Fonts->Build());
    CHECK_FALSE(dnd::core::theme::isPixelFontActive());
    CHECK(dnd::core::theme::canvasFontScale() == Catch::Approx(1.f));

    dnd::core::theme::setActiveFont(dnd::core::AppConfig::UiFont::PressStart2P);
    CHECK(dnd::core::theme::isPixelFontActive());
    CHECK(dnd::core::theme::canvasFontScale() == Catch::Approx(2.f / 3.f));

    ImFont *pixelFont = ImGui::GetIO().FontDefault;
    REQUIRE(pixelFont != nullptr);
    // Родной размер 8 px, базовый масштаб 4/3 -> эффективный размер 10.67 px (8 px на 0.75x, 16 px на 1.5x).
    CHECK(pixelFont->FontSize == Catch::Approx(8.f));
    CHECK(pixelFont->FontSize * pixelFont->Scale == Catch::Approx(32.f / 3.f));

    const sf::Vector2u hd(1920, 1080);
    // Ползунок UI scale должен плавно менять FontGlobalScale без квантования и застревания на 1.0x.
    for (float slider : {0.75f, 0.90f, 1.15f, 1.50f, 2.11f, 3.00f, 4.00f})
    {
        const float applied = dnd::core::applyUiScale(hd, slider);
        CHECK(applied == Catch::Approx(slider));
        CHECK(ImGui::GetIO().FontGlobalScale == Catch::Approx(slider));
    }
    // Эффективные пиксельные размеры на ключевых точках ползунка.
    CHECK(dnd::core::applyUiScale(hd, dnd::core::kUiMinScale) * pixelFont->FontSize * pixelFont->Scale == Catch::Approx(8.f));
    CHECK(dnd::core::applyUiScale(hd, 0.f) * pixelFont->FontSize * pixelFont->Scale == Catch::Approx(16.f));
    CHECK(dnd::core::applyUiScale(sf::Vector2u(3840, 2160), 0.f) * pixelFont->FontSize * pixelFont->Scale == Catch::Approx(32.f));
    // Значения вне допустимого диапазона ограничиваются [kUiMinScale, kUiMaxScale].
    CHECK(dnd::core::applyUiScale(hd, 0.2f) == Catch::Approx(dnd::core::kUiMinScale));
    CHECK(dnd::core::applyUiScale(hd, 10.f) == Catch::Approx(dnd::core::kUiMaxScale));
}

TEST_CASE("Localization: полная двуязычность валидации, случайных встреч, проверок и журнала сессии", "[core][i18n]")
{
    namespace i18n = dnd::core::i18n;
    using Lang = dnd::core::AppConfig::Language;

    struct LangGuard
    {
        Lang prev = i18n::language();
        ~LangGuard() { i18n::setLanguage(prev); }
    } guard;

    ScenarioGraph emptyGraph;
    RandomNode emptyRandom("r");

    dnd::entities::Character hero("Thorin", dnd::entities::CharacterClass::Fighter, 3,
                                  dnd::entities::AbilityScores(16, 14, 14, 10, 12, 8));
    CheckDefinition save;
    save.type = CheckType::SavingThrow;
    save.ability = Ability::Dexterity;
    save.dc = 15;
    const dnd::combat::CheckOutcome outcome = dnd::combat::resolveCheck(hero, save, 14, std::nullopt, 1);

    // --- English ---
    i18n::setLanguage(Lang::English);
    const auto enIssues = emptyGraph.validate();
    REQUIRE(enIssues.size() == 1);
    CHECK(enIssues[0].message == "The scenario is empty: there are no scenes.");
    dnd::utils::Random rngEn(42);
    CHECK(emptyRandom.roll(rngEn).label == "Random encounter");
    CHECK(dnd::combat::formatCheckOutcome(outcome) ==
          "Thorin - DEX Saving Throw: roll 14 +3 = 17 vs DC 15 -> SUCCESS");
    CHECK(std::string(i18n::tr("Custom")) == "Custom");
    CHECK(std::string(i18n::tr("Custom conditions")) == "Custom conditions");

    // --- Russian ---
    i18n::setLanguage(Lang::Russian);
    const auto ruIssues = emptyGraph.validate();
    REQUIRE(ruIssues.size() == 1);
    CHECK(ruIssues[0].message == "Сценарий пуст: нет ни одной сцены.");
    dnd::utils::Random rngRu(42);
    CHECK(emptyRandom.roll(rngRu).label == "Случайная встреча");
    CHECK(dnd::combat::formatCheckOutcome(outcome) ==
          "Thorin - ЛОВ Спасбросок: бросок 14 +3 = 17 против КС 15 -> УСПЕХ");
    CHECK(std::string(i18n::tr("Custom")) == "Своё");
    CHECK(std::string(i18n::tr("Custom conditions")) == "Свои состояния");
    CHECK(std::string(i18n::tr("-HP")) == "-ОЗ");
    CHECK(std::string(i18n::tr("+HP")) == "+ОЗ");
    CHECK(std::string(i18n::tr("Scenario")) == "Сценарий");
    CHECK(i18n::trId("Remove monster##confirm_remove") == "Удалить монстра##confirm_remove");

    ScenarioGraph g;
    g.title = "Test";
    g.emplace<StoryNode>("s1", "Intro");
    g.setStart("s1");
    dnd::simulator::SessionRunner runner;
    runner.setScenario(std::move(g));
    REQUIRE_FALSE(runner.eventLog().empty());
    CHECK(runner.eventLog().back() == "Вход в сцену: Intro");
}

TEST_CASE("EditorWidgets: автоперенос UTF-8 текста без потери данных и сохранение курсора", "[editor][wrap]")
{
    // Моноширинная метрика: каждый UTF-8 символ шириной 10 px.
    auto measureMono = [](const char *begin, const char *end) -> float
    {
        int chars = 0;
        for (const char *p = begin; p < end; ++p)
            if ((static_cast<unsigned char>(*p) & 0xC0) != 0x80)
                ++chars;
        return static_cast<float>(chars) * 10.f;
    };

    // 1. ASCII перенос по пробелам и обратимость 1-в-1.
    const std::string ascii = "The ancient tower looms above the foggy valley.";
    const SoftWrapResult wrappedAscii = wrapTextForWidth(ascii, 140.f, measureMono);
    CHECK(wrappedAscii.text == "The ancient \ntower looms \nabove the \nfoggy valley.");
    REQUIRE(wrappedAscii.softBreaks.size() == 3);
    CHECK(unwrapSoftBreaks(wrappedAscii.text, wrappedAscii.softBreaks) == ascii);

    // 2. Кириллица (UTF-8): перенос не разрывает многобайтовые символы, длинное слово без пробелов
    // переносится ровно по границе символа.
    const std::string cyr = "Старая башня возвышается над туманной долиной";
    const SoftWrapResult wrappedCyr = wrapTextForWidth(cyr, 140.f, measureMono);
    CHECK(wrappedCyr.text == "Старая башня \nвозвышается \nнад туманной \nдолиной");
    CHECK(unwrapSoftBreaks(wrappedCyr.text, wrappedCyr.softBreaks) == cyr);

    const std::string longWord = "Сверхдлинноесловобезпробелов";
    const SoftWrapResult wrappedLong = wrapTextForWidth(longWord, 100.f, measureMono);
    CHECK(wrappedLong.text == "Сверхдлинн\nоесловобез\nпробелов");
    CHECK(unwrapSoftBreaks(wrappedLong.text, wrappedLong.softBreaks) == longWord);

    // 3. Явные переводы строк (\n и \n\n) сохраняются при unwrap, а мягкие — удаляются.
    const std::string paragraphs = "Первая длинная строка абзаца\n\nВторая длинная строка абзаца";
    const SoftWrapResult wrappedPara = wrapTextForWidth(paragraphs, 150.f, measureMono);
    CHECK(wrappedPara.text == "Первая длинная \nстрока абзаца\n\nВторая длинная \nстрока абзаца");
    CHECK(unwrapSoftBreaks(wrappedPara.text, wrappedPara.softBreaks) == paragraphs);

    // 4. Точное сохранение позиции курсора на каждом байтовом смещении при wrap -> unwrap.
    for (std::size_t pos = 0; pos <= cyr.size(); ++pos)
    {
        if (pos < cyr.size() && (static_cast<unsigned char>(cyr[pos]) & 0xC0) == 0x80)
            continue;
        std::vector<int> positions = {static_cast<int>(pos)};
        const SoftWrapResult w = wrapTextForWidth(cyr, 140.f, measureMono, &positions);
        const std::string restored = unwrapSoftBreaks(w.text, w.softBreaks, &positions);
        CHECK(restored == cyr);
        CHECK(positions[0] == static_cast<int>(pos));
    }

    // 5. surviveSoftBreaks: нажатие Enter перед мягким переносом сохраняет реальный '\n'.
    const std::string prev = "hello \nworld";
    const std::vector<int> prevSoft = {6};
    bool deletedSoft = false;

    // Enter на позиции 6 ("hello |\nworld" -> "hello \n|\nworld", cursor = 7)
    const auto afterEnterBefore = surviveSoftBreaks(prev, prevSoft, "hello \n\nworld", 7, &deletedSoft);
    CHECK_FALSE(deletedSoft);
    REQUIRE(afterEnterBefore == std::vector<int>{7});
    std::vector<int> curBefore = {7};
    CHECK(unwrapSoftBreaks("hello \n\nworld", afterEnterBefore, &curBefore) == "hello \nworld");
    CHECK(curBefore[0] == 7);

    // Enter на позиции 7 ("hello \n|world" -> "hello \n\n|world", cursor = 8)
    const auto afterEnterAfter = surviveSoftBreaks(prev, prevSoft, "hello \n\nworld", 8, &deletedSoft);
    CHECK_FALSE(deletedSoft);
    REQUIRE(afterEnterAfter == std::vector<int>{6});
    std::vector<int> curAfter = {8};
    CHECK(unwrapSoftBreaks("hello \n\nworld", afterEnterAfter, &curAfter) == "hello \nworld");
    CHECK(curAfter[0] == 7);

    // Backspace сразу после мягкого переноса ("hello \n|world" -> "hello |world", cursor = 6)
    const auto afterBackspace = surviveSoftBreaks(prev, prevSoft, "hello world", 6, &deletedSoft);
    CHECK(deletedSoft);
    CHECK(afterBackspace.empty());
}
