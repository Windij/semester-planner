#include "Planner.h"

#include <charconv>
#include <iomanip>
#include <iterator>
#include <limits>
#include <locale>
#include <sstream>
#include <string_view>
#include <tuple>

namespace {
constexpr Date firstDate{std::chrono::year{1} / 1 / 1};
constexpr Date lastDate{std::chrono::year{9999} / 12 / 31};

int datePart(std::string_view text) {
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        throw std::invalid_argument("Введите дату в формате ГГГГ-ММ-ДД.");
    }
    return value;
}

void validateDraft(const EventDraft& draft) {
    if (draft.title.find_first_not_of(" \t\v\f") == std::string::npos ||
        draft.title.find_first_of("\r\n") != std::string::npos ||
        draft.title.find('\0') != std::string::npos) {
        throw std::invalid_argument("Название должно содержать текст в одной строке.");
    }
    if (draft.date < firstDate || draft.date > lastDate) {
        throw std::invalid_argument("Дата вне допустимого диапазона.");
    }
    static_cast<void>(parseEventType(static_cast<int>(draft.type)));
    static_cast<void>(parsePriority(static_cast<int>(draft.priority)));
}

template<class T, class Predicate>
std::vector<T> filterBy(const std::vector<T>& values, Predicate condition) {
    std::vector<T> result;
    std::copy_if(values.begin(), values.end(), std::back_inserter(result), condition);
    return result;
}

template<class T, class Compare>
void sortBy(std::vector<T>& values, Compare compare) {
    std::sort(values.begin(), values.end(), compare);
}
}

Date parseDate(const std::string& text) {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-' ||
        text.find_first_not_of("0123456789-") != std::string::npos ||
        std::count(text.begin(), text.end(), '-') != 2) {
        throw std::invalid_argument("Введите дату в формате ГГГГ-ММ-ДД.");
    }
    const std::string_view view{text};
    const int year = datePart(view.substr(0, 4));
    const auto month = static_cast<unsigned>(datePart(view.substr(5, 2)));
    const auto day = static_cast<unsigned>(datePart(view.substr(8, 2)));
    const std::chrono::year_month_day date{std::chrono::year{year} / month / day};
    if (year < 1 || !date.ok()) {
        throw std::invalid_argument("Такой календарной даты нет.");
    }
    return Date{date};
}

std::string formatDate(Date date) {
    const std::chrono::year_month_day parts{date};
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::setfill('0') << std::setw(4) << static_cast<int>(parts.year())
         << '-' << std::setw(2) << static_cast<unsigned>(parts.month())
         << '-' << std::setw(2) << static_cast<unsigned>(parts.day());
    return text.str();
}

EventType parseEventType(int number) {
    if (number < static_cast<int>(EventType::Class) || number > static_cast<int>(EventType::Personal)) {
        throw std::invalid_argument("Выберите тип события от 1 до 4.");
    }
    return static_cast<EventType>(number);
}

Priority parsePriority(int number) {
    if (number < static_cast<int>(Priority::Low) || number > static_cast<int>(Priority::High)) {
        throw std::invalid_argument("Выберите приоритет от 1 до 3.");
    }
    return static_cast<Priority>(number);
}

Planner::Planner(std::unique_ptr<IEventStorage>&& storage) : storage_(std::move(storage)) {
    if (!storage_) {
        throw std::invalid_argument("Планировщику требуется хранилище.");
    }
}

EventId Planner::add(EventDraft draft) {
    validateDraft(draft);
    if (lastId_ == std::numeric_limits<EventId>::max()) {
        throw std::overflow_error("Свободные ID закончились.");
    }
    const EventId id = lastId_ + 1;
    events_.add(Event{id, std::move(draft)});
    lastId_ = id;
    return id;
}

void Planner::edit(EventId id, EventDraft draft) {
    validateDraft(draft);
    if (!events_.replace(Event{id, std::move(draft)})) {
        throw std::invalid_argument("Событие с таким ID не найдено.");
    }
}

void Planner::remove(EventId id) {
    if (!events_.remove(id)) {
        throw std::invalid_argument("Событие с таким ID не найдено.");
    }
}

std::vector<Event> Planner::forDay(Date day, Filters filters) const {
    return select(day, day + std::chrono::days{1}, filters);
}

std::vector<Event> Planner::forWeek(Date day, Filters filters) const {
    const auto weekday = std::chrono::weekday{day}.iso_encoding();
    const Date monday = day - std::chrono::days{static_cast<int>(weekday) - 1};
    return select(monday, monday + std::chrono::days{7}, filters);
}

std::vector<Event> Planner::select(Date from, Date until, Filters filters) const {
    auto selection = filterBy(events_.records(), [from, until, filters](const Event& event) {
        const auto& data = event.details;
        return from <= data.date && data.date < until &&
               (!filters.type || data.type == *filters.type) &&
               (!filters.priority || data.priority == *filters.priority);
    });
    sortBy(selection, [](const Event& left, const Event& right) {
        return std::tie(left.details.date, left.id) < std::tie(right.details.date, right.id);
    });
    return selection;
}

void Planner::save(const std::filesystem::path& path) const {
    storage_->save(path, events_.records());
}

void Planner::load(const std::filesystem::path& path) {
    Repository<Event> loaded;
    EventId largestId = 0;
    for (auto& event : storage_->load(path)) {
        validateDraft(event.details);
        if (event.id == 0) {
            throw std::invalid_argument("В файле есть событие с нулевым ID.");
        }
        largestId = std::max(largestId, event.id);
        loaded.add(std::move(event));
    }
    events_.swap(loaded);
    lastId_ = largestId;
}
