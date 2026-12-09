#pragma once

#include "core/AppConfig.hpp"
#include "utils/ExecutablePath.hpp"

#include <SFML/System/Time.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <utility>

namespace dnd::core
{

    /// Таймер интервального автосохранения с проверкой изменений по снимку JSON
    /// и 3-секундным уведомлением об успешном автосохранении.
    class AutosaveTimer
    {
    public:
        static constexpr float kNoticeDurationSeconds = 4.0f;

        void reset(std::string savedSnapshot = {})
        {
            m_elapsed = sf::Time::Zero;
            m_lastSnapshot = std::move(savedSnapshot);
            m_noticeRemainingSeconds = 0.f;
            m_noticeText.clear();
        }

        void markSaved(std::string snapshot)
        {
            m_elapsed = sf::Time::Zero;
            m_lastSnapshot = std::move(snapshot);
            m_noticeRemainingSeconds = 0.f;
            m_noticeText.clear();
        }

        void markAutosaved(std::string snapshot, std::string noticeText)
        {
            m_elapsed = sf::Time::Zero;
            m_lastSnapshot = std::move(snapshot);
            m_noticeRemainingSeconds = kNoticeDurationSeconds;
            m_noticeText = std::move(noticeText);
        }

        /// Накапливает время, обновляет таймер уведомления и возвращает true при достижении intervalMinutes.
        bool step(sf::Time dt, bool enabled, int intervalMinutes)
        {
            if (m_noticeRemainingSeconds > 0.f)
            {
                m_noticeRemainingSeconds = std::max(0.f, m_noticeRemainingSeconds - dt.asSeconds());
                if (m_noticeRemainingSeconds == 0.f)
                    m_noticeText.clear();
            }

            if (!enabled || intervalMinutes <= 0)
            {
                m_elapsed = sf::Time::Zero;
                return false;
            }

            m_elapsed += dt;
            const float targetSeconds = static_cast<float>(intervalMinutes) * 60.f;
            if (m_elapsed.asSeconds() < targetSeconds)
                return false;

            m_elapsed -= sf::seconds(targetSeconds);
            if (m_elapsed.asSeconds() >= targetSeconds)
                m_elapsed = sf::Time::Zero;
            return true;
        }

        bool needsSave(const std::string &currentSnapshot) const
        {
            return currentSnapshot != m_lastSnapshot;
        }

        bool hasNotice() const { return m_noticeRemainingSeconds > 0.f && !m_noticeText.empty(); }
        float noticeRemainingSeconds() const { return m_noticeRemainingSeconds; }
        const std::string &noticeText() const { return m_noticeText; }

        sf::Time elapsed() const { return m_elapsed; }
        const std::string &lastSnapshot() const { return m_lastSnapshot; }

    private:
        sf::Time m_elapsed = sf::Time::Zero;
        std::string m_lastSnapshot;
        float m_noticeRemainingSeconds = 0.f;
        std::string m_noticeText;
    };

    /// Путь к файлу автосохранения (в saveDir из настроек или в каталоге пользовательских данных).
    inline std::filesystem::path autosaveFilePath(const AppConfig &config, const char *fileName)
    {
        const std::filesystem::path dir = config.saveDir.empty()
                                              ? utils::userDataDir()
                                              : utils::userDataRelativePath(std::filesystem::u8path(config.saveDir));
        return dir / fileName;
    }

} // namespace dnd::core
