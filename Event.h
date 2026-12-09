#pragma once

#include <chrono>
#include <cstdint>
#include <string>

using EventId = std::uint64_t;
using Date = std::chrono::sys_days;

enum class EventType { Class = 1, Deadline, Exam, Personal };
enum class Priority { Low = 1, Normal, High };

struct EventDraft {
    std::string title;
    Date date;
    EventType type;
    Priority priority;
};

struct Event {
    EventId id;
    EventDraft details;
};

[[nodiscard]] Date parseDate(const std::string& text);
[[nodiscard]] std::string formatDate(Date date);
[[nodiscard]] EventType parseEventType(int number);
[[nodiscard]] Priority parsePriority(int number);
