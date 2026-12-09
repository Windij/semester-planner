#pragma once

#include "Event.h"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

// T is a copyable record with an EventId-compatible id member.
template<class T>
class Repository {
public:
    const std::vector<T>& records() const noexcept {
        return records_;
    }

    void add(T record) {
        if (find(record.id) != records_.end()) {
            throw std::invalid_argument("Запись с таким ID уже существует.");
        }
        records_.push_back(std::move(record));
    }

    bool replace(T record) {
        const auto position = find(record.id);
        if (position == records_.end()) {
            return false;
        }
        *position = std::move(record);
        return true;
    }

    bool remove(EventId id) {
        const auto position = find(id);
        if (position == records_.end()) {
            return false;
        }
        records_.erase(position);
        return true;
    }

    void swap(Repository& other) noexcept {
        records_.swap(other.records_);
    }

private:
    typename std::vector<T>::iterator find(EventId id) {
        return std::find_if(records_.begin(), records_.end(), [id](const T& record) {
            return record.id == id;
        });
    }

    std::vector<T> records_;
};

struct Filters {
    std::optional<EventType> type;
    std::optional<Priority> priority;
};

class IEventStorage {
public:
    virtual ~IEventStorage() = default;
    [[nodiscard]] virtual std::vector<Event> load(const std::filesystem::path& path) const = 0;
    virtual void save(const std::filesystem::path& path, const std::vector<Event>& events) const = 0;
};

[[nodiscard]] std::unique_ptr<IEventStorage> makeFileStorage();

class Planner final {
public:
    explicit Planner(std::unique_ptr<IEventStorage>&& storage);

    EventId add(EventDraft draft);
    void edit(EventId id, EventDraft draft);
    void remove(EventId id);

    [[nodiscard]] std::vector<Event> forDay(Date day, Filters filters = {}) const;
    [[nodiscard]] std::vector<Event> forWeek(Date day, Filters filters = {}) const;
    void save(const std::filesystem::path& path) const;
    void load(const std::filesystem::path& path);

private:
    [[nodiscard]] std::vector<Event> select(Date from, Date until, Filters filters) const;

    std::unique_ptr<IEventStorage> storage_;
    Repository<Event> events_;
    EventId lastId_ = 0;
};
