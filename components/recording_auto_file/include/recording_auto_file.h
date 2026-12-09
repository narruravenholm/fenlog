#ifndef RECORDING_AUTO_FILE_H_
#define RECORDING_AUTO_FILE_H_

#include <string>

#include "recording_archive_service.h"

// Files a recording once its transcript exists. With Gemini ready the model decides; otherwise a
// small EN/DE keyword rule does.
namespace recording_auto_file {

enum class Mode : uint8_t {
    kAuto,   // started outside a list: the AI picks Note / Todo / Shopping
    kHint,   // started inside a list (`hint`): stays there unless it clearly belongs elsewhere
    kFixed,  // picked in the "Save to" popup: never moved
};

// Pure keyword rule (no network): "remind me", "I have to", "ich muss", "nicht vergessen", ...
recording_archive_service::RecordingTag ClassifyByKeywords(const std::string& transcript);

// Classify `transcript` and re-tag the recording if it is not a Note. Runs the Gemini call on
// gemini_service's worker, so it returns at once; safe to call from any task.
void FileAsync(const std::string& recording_id,
               const std::string& transcript,
               Mode mode = Mode::kAuto,
               recording_archive_service::RecordingTag hint =
                   recording_archive_service::RecordingTag::kNote);

}  // namespace recording_auto_file

#endif  // RECORDING_AUTO_FILE_H_
