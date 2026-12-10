#include "recording_auto_file.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <vector>

#include "esp_log.h"
#include "feature_flags.h"
#include "gemini_service.h"
#include "topic_service.h"

namespace recording_auto_file {
namespace {

using recording_archive_service::RecordingTag;

constexpr const char* kTag = "AutoFile";

std::string Lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

const char* ListName(RecordingTag tag)
{
    switch (tag) {
        case RecordingTag::kTask:
            return "TODO";
        case RecordingTag::kShopping:
            return "SHOPPING";
        default:
            return "NOTE";
    }
}

RecordingTag ClassifyWithGemini(const std::string& transcript, const RecordingTag* hint, bool* ok)
{
    std::string prompt =
        "You file voice notes for a small notebook device. Decide whether this note is "
        "something to buy (a shopping item), a task the speaker wants to do (a to-do, reminder, "
        "appointment or errand) or just a note or idea. Answer with exactly one word: SHOPPING, "
        "TODO or NOTE.\n";
    if (hint != nullptr) {
        prompt += std::string("The speaker recorded it while looking at the ") + ListName(*hint) +
                  " list, so answer " + ListName(*hint) +
                  " unless the note very clearly belongs to another list.\n";
    }
    prompt += "\nVoice note:\n" + transcript;
    const gemini_service::TextResult result = gemini_service::GenerateText(prompt);
    *ok = result.success;
    if (!result.success) {
        return RecordingTag::kNote;
    }
    const std::string answer = Lower(result.text);
    if (answer.find("shopping") != std::string::npos) {
        return RecordingTag::kShopping;
    }
    const bool todo = answer.find("todo") != std::string::npos ||
                      answer.find("to-do") != std::string::npos ||
                      answer.find("to do") != std::string::npos;
    return todo ? RecordingTag::kTask : RecordingTag::kNote;
}

topic_service::Section SectionFor(RecordingTag tag)
{
    switch (tag) {
        case RecordingTag::kTask:
            return topic_service::Section::kTodos;
        case RecordingTag::kShopping:
            return topic_service::Section::kShopping;
        default:
            return topic_service::Section::kNotes;
    }
}

std::string Trim(const std::string& text)
{
    size_t a = 0;
    size_t b = text.size();
    while (a < b && (std::isspace(static_cast<unsigned char>(text[a])) || text[a] == '"' ||
                     text[a] == '*' || text[a] == '.')) {
        ++a;
    }
    while (b > a && (std::isspace(static_cast<unsigned char>(text[b - 1])) || text[b - 1] == '"' ||
                     text[b - 1] == '*' || text[b - 1] == '.')) {
        --b;
    }
    return text.substr(a, b - a);
}

// "The AI adds one tag from your list" (design S20i/S95i/S67): picks a topic of the recording's
// section, or -- with Suggest new tags on -- proposes a new one (stored as suggested).
void AssignTopic(const std::string& recording_id, const std::string& transcript, RecordingTag tag)
{
    // Settings > Features > Auto topics + tags off: entries stay unsorted.
    if (!feature_flags::Get().auto_topics) {
        return;
    }
    const topic_service::Section section = SectionFor(tag);
    std::vector<topic_service::Topic> topics;
    for (const topic_service::Topic& topic : topic_service::GetSnapshot().topics) {
        if (topic.section == section && topic.pending_delete_since == 0) {
            topics.push_back(topic);
        }
    }
    const bool may_suggest = feature_flags::Get().suggest_tags;
    if (topics.empty() && !may_suggest) {
        return;
    }
    const char* kind = section == topic_service::Section::kShopping ? "shopping category"
                       : section == topic_service::Section::kTodos  ? "to-do topic"
                                                                    : "note tag";
    std::string list;
    for (const topic_service::Topic& topic : topics) {
        list += (list.empty() ? "" : ", ") + topic.name;
    }
    std::string prompt = std::string("Pick the ") + kind + " that fits this voice note best from " +
                         "this list: " + (list.empty() ? "(empty)" : list) +
                         ".\nAnswer with exactly the name from the list. ";
    prompt += may_suggest ? "If none fits, answer NEW: followed by a new " + std::string(kind) +
                                " of one or two words in the language of the note."
                          : "If none fits, answer NONE.";
    prompt += "\n\nVoice note:\n" + transcript;
    const gemini_service::TextResult result = gemini_service::GenerateText(prompt);
    if (!result.success) {
        return;
    }
    const std::string answer = Trim(result.text.substr(0, result.text.find('\n')));
    const std::string lower = Lower(answer);
    std::string topic_id;
    for (const topic_service::Topic& topic : topics) {
        if (Lower(topic.name) == lower) {
            topic_id = topic.id;
            break;
        }
    }
    if (topic_id.empty() && may_suggest && lower.rfind("new:", 0) == 0) {
        const std::string name = Trim(answer.substr(4));
        if (!name.empty() && name.size() <= 24) {
            // An earlier suggestion with the same name is reused.
            for (const topic_service::Topic& topic : topic_service::GetSnapshot().topics) {
                if (topic.section == section && Lower(topic.name) == Lower(name)) {
                    topic_id = topic.id;
                }
            }
            if (topic_id.empty()) {
                topic_id = topic_service::CreateSuggested(name, section);
            }
        }
    }
    if (!topic_id.empty()) {
        (void)recording_archive_service::SetRecordingTopics(recording_id, {topic_id});
        ESP_LOGI(kTag, "Tagged %s with topic %s", recording_id.c_str(), topic_id.c_str());
    }
}

}  // namespace

RecordingTag ClassifyByKeywords(const std::string& transcript)
{
    static constexpr std::array<const char*, 10> kShoppingPhrases = {
        "buy ", "shopping list", "groceries", "we need more", "we're out of", "kaufen",
        "einkaufen", "einkaufsliste", "besorgen", "wir brauchen",
    };
    static constexpr std::array<const char*, 18> kTaskPhrases = {
        "remind me", "to do", "todo", "to-do", "i have to", "i need to", "i must", "don't forget",
        "do not forget", "need to buy", "call ", "ich muss", "nicht vergessen", "erinnere mich",
        "erinner mich", "muss noch", "termin", "anrufen",
    };
    const std::string text = " " + Lower(transcript) + " ";
    for (const char* phrase : kShoppingPhrases) {
        if (text.find(phrase) != std::string::npos) {
            return RecordingTag::kShopping;
        }
    }
    for (const char* phrase : kTaskPhrases) {
        if (text.find(phrase) != std::string::npos) {
            return RecordingTag::kTask;
        }
    }
    return RecordingTag::kNote;
}

void FileAsync(const std::string& recording_id,
               const std::string& transcript,
               Mode mode,
               RecordingTag hint)
{
    if (recording_id.empty() || transcript.empty()) {
        return;
    }
    if (!feature_flags::ServerConnected()) {
        // Gemini key only: the recording stays where it was saved (the list it was recorded
        // in, or the one picked in "Save to"); sorting, days and tags come with a server.
        ESP_LOGI(kTag, "Kept %s where it was recorded (no server)", recording_id.c_str());
        return;
    }
    gemini_service::RunOnWorker([recording_id, transcript, mode, hint]() {
        const bool online = gemini_service::GetSnapshot().runtime.ready;
        if (mode == Mode::kFixed) {
            // Picked in the "Save to" popup: only the tag / category is left to the AI.
            if (online) {
                AssignTopic(recording_id, transcript, hint);
            }
            return;
        }
        bool gemini_ok = false;
        RecordingTag tag = mode == Mode::kHint ? hint : RecordingTag::kNote;
        if (gemini_service::GetSnapshot().runtime.ready) {
            tag = ClassifyWithGemini(transcript, mode == Mode::kHint ? &hint : nullptr,
                                     &gemini_ok);
        }
        if (!gemini_ok) {
            // Offline: the list it was recorded in wins; otherwise the keyword rule decides.
            tag = mode == Mode::kHint ? hint : ClassifyByKeywords(transcript);
        }
        // Settings > Features: a switched-off section never receives recordings.
        const feature_flags::Flags flags = feature_flags::Get();
        if ((tag == RecordingTag::kShopping && !flags.shopping) ||
            (tag == RecordingTag::kTask && !flags.todos)) {
            tag = RecordingTag::kNote;
        }
        ESP_LOGI(kTag, "Filed %s as %s (%s)", recording_id.c_str(),
                 recording_archive_service::TagName(tag), gemini_ok ? "gemini" : "fallback");
        // Already saved as `hint` (kHint) or as a Note (kAuto): only a change needs a write.
        if (tag != (mode == Mode::kHint ? hint : RecordingTag::kNote)) {
            (void)recording_archive_service::UpdateRecordingTag(recording_id, tag);
        }
        if (gemini_ok) {
            AssignTopic(recording_id, transcript, tag);
        }
    });
}

}  // namespace recording_auto_file
