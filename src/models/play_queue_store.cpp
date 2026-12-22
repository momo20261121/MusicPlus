#include "models/play_queue_store.hpp"

#include "models/app_settings.hpp"

#include <charconv>
#include <fstream>
#include <iterator>
#include <vector>

namespace music {
namespace {

constexpr std::string_view kHeader = "music-queue\t1";

// Tabs, newlines, and backslashes in names would break the line format.
std::string escape(std::string_view text)
{
    std::string escaped;
    escaped.reserve(text.size());
    for (const char character : text) {
        switch (character) {
            case '\\':
                escaped += "\\\\";
                break;
            case '\t':
                escaped += "\\t";
                break;
            case '\n':
                escaped += "\\n";
                break;
            case '\r':
                escaped += "\\r";
                break;
            default:
                escaped += character;
        }
    }
    return escaped;
}

std::string unescape(std::string_view text)
{
    std::string plain;
    plain.reserve(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] != '\\' || index + 1 == text.size()) {
            plain += text[index];
            continue;
        }
        const char code = text[++index];
        plain += code == 't' ? '\t' : code == 'n' ? '\n' : code == 'r' ? '\r' : code;
    }
    return plain;
}

std::vector<std::string_view> split(std::string_view line)
{
    std::vector<std::string_view> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t tab = line.find('\t', start);
        fields.push_back(line.substr(start, tab == std::string_view::npos ? std::string_view::npos : tab - start));
        if (tab == std::string_view::npos) {
            return fields;
        }
        start = tab + 1;
    }
}

template <typename Number>
bool parseNumber(std::string_view text, Number& value)
{
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size();
}

}  // namespace

std::string serializeQueue(const SavedQueue& saved)
{
    const PlayQueue::State& queue = saved.queue;
    std::string text(kHeader);
    text += "\nshuffle\t" + std::to_string(queue.shuffle ? 1 : 0);
    text += "\nrepeat\t" + std::to_string(static_cast<int>(queue.repeat));
    text +=
        "\ncurrent\t" + std::to_string(queue.current == PlayQueue::kNone ? -1 : static_cast<long long>(queue.current));
    text += "\nposition\t" + std::to_string(saved.position_ms);
    text += "\nsource\t" + escape(queue.source_name);
    for (const std::int64_t id : queue.source_ids) {
        text += "\nsource-track\t" + std::to_string(id);
    }
    for (const QueueEntry& entry : queue.entries) {
        const Track& track = entry.track;
        text += "\nentry\t" + std::to_string(entry.added() ? -1 : static_cast<long long>(entry.source_index));
        text += '\t' + std::to_string(track.id) + '\t' + std::to_string(track.duration_ms);
        text += '\t' + escape(track.path.string()) + '\t' + escape(track.title) + '\t' + escape(track.artist) + '\t' +
                escape(track.album);
    }
    text += '\n';
    return text;
}

std::optional<SavedQueue> parseQueue(std::string_view text)
{
    SavedQueue saved;
    PlayQueue::State& queue = saved.queue;
    bool header = false;
    long long current = -1;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = text.find('\n', start);
        const std::string_view line =
            text.substr(start, end == std::string_view::npos ? text.size() - start : end - start);
        start = end == std::string_view::npos ? text.size() : end + 1;
        if (line.empty()) {
            continue;
        }
        if (!header) {
            if (line != kHeader) {
                return std::nullopt;
            }
            header = true;
            continue;
        }
        const std::vector<std::string_view> fields = split(line);
        const std::string_view name = fields[0];
        if (fields.size() == 2 && name == "mode") {
            // Earlier versions had one mode: Sequential, Shuffle (which went on after the last
            // track), Repeat All, or Repeat One.
            int mode = 0;
            if (parseNumber(fields[1], mode) && mode >= 0 && mode <= 3) {
                queue.shuffle = mode == 1;
                queue.repeat = mode == 0 ? RepeatMode::Off : mode == 3 ? RepeatMode::One : RepeatMode::All;
            }
        } else if (fields.size() == 2 && name == "shuffle") {
            int shuffle = 0;
            if (parseNumber(fields[1], shuffle) && (shuffle == 0 || shuffle == 1)) {
                queue.shuffle = shuffle == 1;
            }
        } else if (fields.size() == 2 && name == "repeat") {
            int repeat = 0;
            if (parseNumber(fields[1], repeat) && repeat >= 0 && repeat <= static_cast<int>(RepeatMode::One)) {
                queue.repeat = static_cast<RepeatMode>(repeat);
            }
        } else if (fields.size() == 2 && name == "current") {
            parseNumber(fields[1], current);
        } else if (fields.size() == 2 && name == "position") {
            parseNumber(fields[1], saved.position_ms);
        } else if (fields.size() == 2 && name == "source") {
            queue.source_name = unescape(fields[1]);
        } else if (fields.size() == 2 && name == "source-track") {
            std::int64_t id = 0;
            if (parseNumber(fields[1], id)) {
                queue.source_ids.push_back(id);
            }
        } else if (fields.size() == 8 && name == "entry") {
            long long source_index = -1;
            QueueEntry entry;
            if (!parseNumber(fields[1], source_index) || !parseNumber(fields[2], entry.track.id) ||
                !parseNumber(fields[3], entry.track.duration_ms)) {
                continue;
            }
            entry.source_index = source_index < 0 ? QueueEntry::kAdded : static_cast<std::size_t>(source_index);
            entry.track.path = unescape(fields[4]);
            entry.track.title = unescape(fields[5]);
            entry.track.artist = unescape(fields[6]);
            entry.track.album = unescape(fields[7]);
            queue.entries.push_back(std::move(entry));
        }
    }
    if (!header) {
        return std::nullopt;
    }
    queue.current = current >= 0 && static_cast<std::size_t>(current) < queue.entries.size()
                        ? static_cast<std::size_t>(current)
                        : PlayQueue::kNone;
    return saved;
}

bool saveQueue(const std::filesystem::path& path, const SavedQueue& saved)
{
    return writeTextFileAtomically(path, serializeQueue(saved));
}

std::optional<SavedQueue> loadQueue(const std::filesystem::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return std::nullopt;
    }
    const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    return parseQueue(text);
}

}  // namespace music
