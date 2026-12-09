#include "recording_auto_file.h"

#include <algorithm>
#include <array>
#include <cctype>

#include "esp_log.h"
#include "feature_flags.h"
#include "gemini_service.h"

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
    return answer.find("todo") != std::string::npos ? RecordingTag::kTask : RecordingTag::kNote;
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
    if (recording_id.empty() || transcript.empty() || mode == Mode::kFixed) {
        return;
    }
    gemini_service::RunOnWorker([recording_id, transcript, mode, hint]() {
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
    });
}

}  // namespace recording_auto_file
