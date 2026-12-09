#include "Planner.h"

#include <charconv>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
struct InputClosed {};

#ifdef _WIN32
std::string readConsoleLine(HANDLE input) {
    std::wstring line;
    wchar_t buffer[256];
    do {
        DWORD count = 0;
        if (!ReadConsoleW(input, buffer, 256, &count, nullptr) || count == 0) {
            throw InputClosed{};
        }
        line.append(buffer, count);
    } while (line.back() != L'\n');

    line.pop_back();
    if (!line.empty() && line.back() == L'\r') {
        line.pop_back();
    }
    if (line == L"\x1a") {
        throw InputClosed{};
    }
    if (line.empty()) {
        return {};
    }
    if (line.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw std::invalid_argument("Слишком длинная строка.");
    }

    const auto length = static_cast<int>(line.size());
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, line.data(), length,
                                         nullptr, 0, nullptr, nullptr);
    if (size == 0) {
        throw std::invalid_argument("Не удалось прочитать символы Unicode.");
    }
    std::string utf8(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, line.data(), length,
                            utf8.data(), size, nullptr, nullptr) == 0) {
        throw std::invalid_argument("Не удалось прочитать символы Unicode.");
    }
    return utf8;
}
#endif

std::string readLine(std::string_view prompt) {
    std::cout << prompt << std::flush;
#ifdef _WIN32
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(input, &mode) && (mode & ENABLE_LINE_INPUT)) {
        return readConsoleLine(input);
    }
#endif
    std::string line;
    if (!std::getline(std::cin, line)) {
        throw InputClosed{};
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return line;
}

template<class Number>
Number readNumber(std::string_view prompt) {
    const std::string line = readLine(prompt);
    const auto first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        throw std::invalid_argument("Введите целое число.");
    }
    const auto last = line.find_last_not_of(" \t\r");
    const char* const begin = line.data() + first;
    const char* const end = line.data() + last + 1;
    Number value{};
    const auto [position, error] = std::from_chars(begin, end, value);
    if (error != std::errc{} || position != end) {
        throw std::invalid_argument("Введите целое число в допустимом диапазоне.");
    }
    return value;
}

std::string_view label(EventType type) {
    switch (type) {
        case EventType::Class: return "Пара";
        case EventType::Deadline: return "Дедлайн";
        case EventType::Exam: return "Экзамен";
        case EventType::Personal: return "Личная задача";
    }
    return "Неизвестный тип";
}

std::string_view label(Priority priority) {
    switch (priority) {
        case Priority::Low: return "Низкий";
        case Priority::Normal: return "Обычный";
        case Priority::High: return "Высокий";
    }
    return "Неизвестный приоритет";
}

EventDraft readDraft() {
    std::string title = readLine("Название: ");
    const Date date = parseDate(readLine("Дата (ГГГГ-ММ-ДД): "));
    const auto type = parseEventType(readNumber<int>(
        "Тип (1 — пара, 2 — дедлайн, 3 — экзамен, 4 — личная задача): "));
    const auto priority = parsePriority(readNumber<int>(
        "Приоритет (1 — низкий, 2 — обычный, 3 — высокий): "));
    return EventDraft{std::move(title), date, type, priority};
}

Filters readFilters() {
    Filters filters;
    const int type = readNumber<int>(
        "Тип (0 — все, 1 — пара, 2 — дедлайн, 3 — экзамен, 4 — личная задача): ");
    if (type != 0) {
        filters.type = parseEventType(type);
    }
    const int priority = readNumber<int>(
        "Приоритет (0 — все, 1 — низкий, 2 — обычный, 3 — высокий): ");
    if (priority != 0) {
        filters.priority = parsePriority(priority);
    }
    return filters;
}

std::filesystem::path readPath(std::string_view prompt) {
    const std::string name = readLine(prompt);
    if (name.find_first_not_of(" \t\r") == std::string::npos || name.find('\0') != std::string::npos) {
        throw std::invalid_argument("Укажите допустимое имя файла.");
    }
    return std::filesystem::path{std::u8string{name.begin(), name.end()}};
}

void printEvents(const std::vector<Event>& events) {
    if (events.empty()) {
        std::cout << "Подходящих событий нет.\n";
        return;
    }
    for (const Event& event : events) {
        const auto& data = event.details;
        std::cout << '#' << event.id << " | " << formatDate(data.date) << " | "
                  << label(data.type) << " | " << label(data.priority) << " | " << data.title << '\n';
    }
}

bool discardUnsaved() {
    return readLine("Есть несохранённые изменения. Продолжить? (1 — да, иначе — отмена): ") == "1";
}

void runMenu(Planner& planner) {
    bool changed = false;
    for (;;) {
        try {
            std::cout << "\n1 — Добавить событие\n2 — Редактировать событие\n3 — Удалить событие\n"
                         "4 — Расписание на день\n5 — Расписание на неделю\n"
                         "6 — Сохранить\n7 — Загрузить\n0 — Выйти\n";
            switch (readNumber<int>("Команда: ")) {
                case 0:
                    if (!changed || discardUnsaved()) {
                        return;
                    }
                    break;
                case 1: {
                    const EventId id = planner.add(readDraft());
                    changed = true;
                    std::cout << "Добавлено событие #" << id << ".\n";
                    break;
                }
                case 2: {
                    const auto id = readNumber<EventId>("ID события: ");
                    planner.edit(id, readDraft());
                    changed = true;
                    std::cout << "Событие обновлено.\n";
                    break;
                }
                case 3:
                    planner.remove(readNumber<EventId>("ID события: "));
                    changed = true;
                    std::cout << "Событие удалено.\n";
                    break;
                case 4: {
                    const Date date = parseDate(readLine("Дата (ГГГГ-ММ-ДД): "));
                    printEvents(planner.forDay(date, readFilters()));
                    break;
                }
                case 5: {
                    const Date date = parseDate(readLine("Любая дата нужной недели (ГГГГ-ММ-ДД): "));
                    printEvents(planner.forWeek(date, readFilters()));
                    break;
                }
                case 6:
                    planner.save(readPath("Имя файла для сохранения (существующий файл будет заменён): "));
                    changed = false;
                    std::cout << "Расписание сохранено.\n";
                    break;
                case 7:
                    if (!changed || discardUnsaved()) {
                        planner.load(readPath("Имя файла для загрузки: "));
                        changed = false;
                        std::cout << "Расписание загружено.\n";
                    }
                    break;
                default:
                    std::cout << "Выберите команду от 0 до 7.\n";
            }
        } catch (const InputClosed&) {
            if (changed) {
                std::cout << "\nВвод завершён. Последние изменения остались несохранёнными.\n";
            }
            return;
        } catch (const std::exception& error) {
            std::cout << "Ошибка. " << error.what() << '\n';
        }
    }
}
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    try {
        auto storage = makeFileStorage();
        Planner planner{std::move(storage)};
        std::cout << "Планировщик учебного семестра\n";
        runMenu(planner);
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "Не удалось запустить планировщик. " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
