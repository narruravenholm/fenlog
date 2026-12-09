#ifndef RECORDING_AUTO_FILE_H_
#define RECORDING_AUTO_FILE_H_

#include <string>

#include "recording_archive_service.h"

// "The AI files every recording": there is no save-as menu any more. A new recording is saved as a
// Note; once its transcript exists this decides whether it is a Todo instead and re-tags it.
// With Gemini ready the model decides; otherwise a small EN/DE keyword rule does.
namespace recording_auto_file {

// Pure keyword rule (no network): "remind me", "I have to", "ich muss", "nicht vergessen", ...
recording_archive_service::RecordingTag ClassifyByKeywords(const std::string& transcript);

// Classify `transcript` and re-tag the recording if it is not a Note. Runs the Gemini call on
// gemini_service's worker, so it returns at once; safe to call from any task.
void FileAsync(const std::string& recording_id, const std::string& transcript);

}  // namespace recording_auto_file

#endif  // RECORDING_AUTO_FILE_H_
