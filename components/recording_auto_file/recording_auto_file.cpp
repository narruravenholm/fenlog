#include "recording_auto_file.h"

#include <algorithm>
#include <array>
#include <cctype>

#include "esp_log.h"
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

RecordingTag ClassifyWithGemini(const std::string& transcript, bool* ok)
{
    const std::string prompt =
        "You file voice notes for a small notebook device. Decide whether this note is a task "
        "the speaker wants to do (a to-do, reminder, appointment or errand) or just a note or "
        "idea. Answer with exactly one word: TODO or NOTE.\n\nVoice note:\n" +
        transcript;
    const gemini_service::TextResult result = gemini_service::GenerateText(prompt);
    *ok = result.success;
    if (!result.success) {
        return RecordingTag::kNote;
    }
    const std::string answer = Lower(result.text);
    return answer.find("todo") != std::string::npos ? RecordingTag::kTask : RecordingTag::kNote;
}

}  // namespace

RecordingTag ClassifyByKeywords(const std::string& transcript)
{
    static constexpr std::array<const char*, 18> kTaskPhrases = {
        "remind me", "to do", "todo", "to-do", "i have to", "i need to", "i must", "don't forget",
        "do not forget", "need to buy", "call ", "ich muss", "nicht vergessen", "erinnere mich",
        "erinner mich", "muss noch", "termin", "anrufen",
    };
    const std::string text = " " + Lower(transcript) + " ";
    for (const char* phrase : kTaskPhrases) {
        if (text.find(phrase) != std::string::npos) {
            return RecordingTag::kTask;
        }
    }
    return RecordingTag::kNote;
}

void FileAsync(const std::string& recording_id, const std::string& transcript)
{
    if (recording_id.empty() || transcript.empty()) {
        return;
    }
    gemini_service::RunOnWorker([recording_id, transcript]() {
        bool gemini_ok = false;
        RecordingTag tag = RecordingTag::kNote;
        if (gemini_service::GetSnapshot().runtime.ready) {
            tag = ClassifyWithGemini(transcript, &gemini_ok);
        }
        if (!gemini_ok) {
            tag = ClassifyByKeywords(transcript);
        }
        ESP_LOGI(kTag, "Filed %s as %s (%s)", recording_id.c_str(),
                 recording_archive_service::TagName(tag), gemini_ok ? "gemini" : "keywords");
        if (tag != RecordingTag::kNote) {
            (void)recording_archive_service::UpdateRecordingTag(recording_id, tag);
        }
    });
}

}  // namespace recording_auto_file
