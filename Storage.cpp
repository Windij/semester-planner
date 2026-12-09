#include "Planner.h"

#include <charconv>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string_view>

namespace {
constexpr std::string_view fileHeader = "semester-planner 1";

// Reserve a private staging directory on the same filesystem as the output.
class StagedFile final {
public:
    explicit StagedFile(const std::filesystem::path& destination) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        for (unsigned attempt = 0; attempt < 100; ++attempt) {
            auto directory = destination.parent_path() /
                (".semester-planner-" + std::to_string(stamp) + "-" + std::to_string(attempt));
            auto file = directory / "data";
            if (std::filesystem::create_directory(directory)) {
                directory_ = std::move(directory);
                file_ = std::move(file);
                return;
            }
        }
        throw std::runtime_error("Не удалось создать временный файл для сохранения.");
    }

    StagedFile(const StagedFile&) = delete;
    StagedFile& operator=(const StagedFile&) = delete;

    ~StagedFile() {
        std::error_code ignored;
        std::filesystem::remove(file_, ignored);
        std::filesystem::remove(directory_, ignored);
    }

    const std::filesystem::path& path() const noexcept {
        return file_;
    }

private:
    std::filesystem::path directory_;
    std::filesystem::path file_;
};

Event parseRecord(const std::string& line) {
    std::istringstream input{line};
    input.imbue(std::locale::classic());
    std::string idText;
    std::string date;
    int type = 0;
    int priority = 0;
    std::string title;
    if (!(input >> idText >> date >> type >> priority)) {
        throw std::invalid_argument("Не удалось прочитать поля события.");
    }

    EventId id = 0;
    const auto [end, error] = std::from_chars(idText.data(), idText.data() + idText.size(), id);
    if (error != std::errc{} || end != idText.data() + idText.size() || id == 0) {
        throw std::invalid_argument("Некорректный ID события.");
    }

    input >> std::ws;
    if (input.peek() != '"' || !(input >> std::quoted(title))) {
        throw std::invalid_argument("Некорректное название события.");
    }
    input >> std::ws;
    if (!input.eof()) {
        throw std::invalid_argument("После названия найдены лишние данные.");
    }
    return Event{id, EventDraft{std::move(title), parseDate(date), parseEventType(type), parsePriority(priority)}};
}

class FileEventStorage final : public IEventStorage {
public:
    std::vector<Event> load(const std::filesystem::path& path) const override {
        std::ifstream input{path};
        if (!input) {
            throw std::runtime_error("Не удалось открыть файл расписания для чтения.");
        }

        std::string line;
        if (!std::getline(input, line)) {
            throw std::runtime_error("Не удалось прочитать заголовок файла расписания.");
        }
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line != fileHeader) {
            throw std::runtime_error("Неизвестный формат файла расписания.");
        }

        std::vector<Event> events;
        std::size_t lineNumber = 1;
        while (std::getline(input, line)) {
            ++lineNumber;
            try {
                events.push_back(parseRecord(line));
            } catch (const std::invalid_argument& error) {
                throw std::runtime_error("Строка " + std::to_string(lineNumber) + ". " + error.what());
            }
        }
        if (input.bad() || !input.eof()) {
            throw std::runtime_error("Ошибка чтения файла расписания.");
        }
        return events;
    }

    void save(const std::filesystem::path& path, const std::vector<Event>& events) const override {
        if (path.filename().empty()) {
            throw std::invalid_argument("Укажите имя файла для сохранения.");
        }
        const auto destination = std::filesystem::absolute(path);
        if (const auto status = std::filesystem::symlink_status(destination);
            std::filesystem::exists(status) && !std::filesystem::is_regular_file(status)) {
            throw std::invalid_argument("Указанный путь не является обычным файлом.");
        }

        const StagedFile staged{destination};
        std::ofstream output{staged.path()};
        if (!output) {
            throw std::runtime_error("Не удалось открыть файл расписания для записи.");
        }
        output.imbue(std::locale::classic());
        output << fileHeader << '\n';
        for (const Event& event : events) {
            const auto& data = event.details;
            output << event.id << ' ' << formatDate(data.date) << ' '
                   << static_cast<int>(data.type) << ' ' << static_cast<int>(data.priority) << ' '
                   << std::quoted(data.title) << '\n';
        }
        output.close();
        if (!output) {
            throw std::runtime_error("Ошибка записи файла расписания.");
        }
        std::filesystem::rename(staged.path(), destination);
    }
};
}

std::unique_ptr<IEventStorage> makeFileStorage() {
    return std::make_unique<FileEventStorage>();
}
