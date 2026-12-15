#pragma once

#include "core/AppConfig.hpp"

#include <array>
#include <cstddef>
#include <string>

namespace dnd::core::i18n
{

    /// Устанавливает текущий язык интерфейса (вызывать при старте и из Options).
    void setLanguage(AppConfig::Language language);

    /// Текущий язык интерфейса.
    AppConfig::Language language();

    /// Переводит строку интерфейса. Ключ — английский текст (как он выглядит в коде).
    /// В режиме English возвращает ключ без изменений; в режиме Russian — перевод из
    /// словаря, либо сам ключ, если перевод ещё не добавлен (чтобы ничего не ломалось).
    const char *tr(const char *enKey);

    /// Как tr(), но для ImGui-меток вида "Text##id": переводится только часть до "##",
    /// суффикс-идентификатор сохраняется. Результат используйте как trId("..").c_str().
    std::string trId(const char *enKey);

    /// Переводит все элементы массива строк (для Combo со списками названий).
    template <std::size_t N>
    std::array<const char *, N> trAll(const char *const (&items)[N])
    {
        std::array<const char *, N> out{};
        for (std::size_t i = 0; i < N; ++i)
            out[i] = tr(items[i]);
        return out;
    }

} // namespace dnd::core::i18n
