#ifndef RECORDING_SESSION_SERVICE_H_
#define RECORDING_SESSION_SERVICE_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "esp_err.h"
#include "recording_archive_service.h"
#include "recording_service.h"
#include "topic_service.h"
#include "transcription_service.h"

namespace recording_session_service {

// kStartCue/kStopCue bracket the capture with an audible cue. The tag menu follows the stop
// cue directly (there is no on-device playback); the clip is still only in PSRAM at that
// point, so a bad take can be discarded from the tag menu without ever reaching the SD card.
enum class Phase : uint8_t {
    kIdle = 0,
    kArmed,
    kStartCue,
    kRecording,
    kStopCue,
    kAwaitingTagSelection,
    kSaving,
    kTranscribing,
    kComplete,
    kFailed,
};

// Tracks the "Topic" tag option's in-place transcribe/distill/create flow, which -- unlike
// Note/Task/Idea/Discard -- reaches kComplete twice for one take (once immediately, once when
// the async worker job finishes) with two different outcomes to show. app_shell uses this to
// pick the right toast icon instead of the generic complete/discard one.
enum class TopicActionState : uint8_t {
    kNone = 0,
    kInProgress,
    kSucceeded,
    kFailed,
};

enum class BlockedReason : uint8_t {
    kNone = 0,
    kLockScreenActive,
    kOverlayVisible,
    kStorageBusy,
    kRecorderUnavailable,
    kTranscriptionInFlight,
};

// Where a take was started: decides where it is filed (see AdvanceToTagSelection).
//  kAsk     Home / Lock screen: the "Save to" popup asks.
//  kNote/kTask/kShopping  inside that list: saved there; the AI moves it only when the
//           transcript clearly belongs elsewhere.
//  kAuto    any other screen: the AI decides.
// kTopic: recorded on a section's topic list -- the take becomes a new topic of `topic_section`.
enum class Origin : uint8_t { kAuto, kAsk, kNote, kTask, kShopping, kTopic };

struct Context {
    bool lock_screen_active = false;
    bool overlay_visible = false;
    Origin origin = Origin::kAuto;
    topic_service::Section topic_section = topic_service::Section::kNotes;
};

struct Snapshot {
    bool initialized = false;
    bool allowed = false;
    BlockedReason blocked_reason = BlockedReason::kNone;
    Phase phase = Phase::kIdle;
    bool has_clip = false;
    bool clip_saved = false;
    bool transcript_saved = false;
    TopicActionState last_topic_action = TopicActionState::kNone;
    bool request_in_flight = false;
    size_t recorded_samples = 0;
    uint32_t duration_ms = 0;
    uint32_t max_recording_ms = 0;
    uint8_t input_level_percent = 0;
    recording_service::StopReason stop_reason = recording_service::StopReason::kNone;
    std::string last_saved_recording_id = {};
    std::string last_saved_recording_path = {};
    std::string last_saved_transcript_path = {};
    std::string last_transcript = {};
    std::string last_status_message = {};
    std::string last_error_code = {};
    std::string last_error_message = {};
    // True while in kAwaitingTagSelection only when the take asks where it goes (Home / Lock).
    bool asks_destination = false;
};

struct Event {
    Snapshot snapshot = {};
};

struct TagOption {
    recording_archive_service::RecordingTag tag = recording_archive_service::RecordingTag::kNote;
    std::string_view label_text = {};
    // When true, selecting this option throws the recording away instead of
    // archiving it; the `tag` field is unused. Marks intent explicitly so the
    // discard path can't break if the option order changes.
    bool is_discard = false;
    // When true, the recording is never archived either -- instead it's transcribed in place,
    // distilled into a short name, and added to topic_service's registry as a new topic. Like
    // is_discard, `tag` is unused.
    bool is_topic = false;
};

using EventHandler = void (*)(const Event& event, void* context);

esp_err_t Init();
void SetEventHandler(EventHandler handler, void* context);
// Mirrors gemini_service/timezone_service's network hook: gemini_service's `ready` flag
// reflects "configured and has authenticated at some point", not live connectivity, so it
// stays true across a later Wi-Fi disconnect. Without this, a note recorded with Wi-Fi off
// (after a prior successful auth) would be treated as online: transcription would be
// attempted (and fail) instead of being flagged pending_transcription for automatic retry.
void SetNetworkConnected(bool connected);
Snapshot GetSnapshot();
const std::array<TagOption, 5>& TagOptions();

bool HandlePowerPressDown(const Context& context);
bool HandlePowerLongPressStart(const Context& context);
bool HandlePowerPressUp(const Context& context);
bool SubmitTagSelection(int selected_index);
// "+ Add by voice" on the tag list: the next take (started within a minute) becomes a topic.
void ArmTopicCapture(topic_service::Section section = topic_service::Section::kNotes);
void DisarmTopicCapture();
// True once after ArmTopicCapture (cleared by the call). Index of the Topic tag option, for
// SubmitTagSelection.
bool ConsumeTopicCaptureArmed();
int TopicOptionIndex();
// A voice-added topic still being transcribed (kInProgress) or whose last attempt failed
// (kFailed), and the section it belongs to; kNone otherwise. Survives the session going idle,
// so the topic list can show a pending row until the job is done.
TopicActionState TopicCaptureState(topic_service::Section* section);
// Retries the last failed voice topic (its clip is kept in RAM until then). False if none.
bool RetryFailedTopicCapture();
// Re-run transcription on an already-archived recording (e.g. an audio-only idea). Reuses the
// live transcription pipeline: on success the transcript is saved to SD and the usual toasts
// fire. Returns false if it can't start (busy, clip unreadable, provider not ready).
bool BeginArchivedTranscription(const std::string& recording_id);

void HandleRecordingEvent(const recording_service::Event& event);
void HandleTranscriptionEvent(const transcription_service::Event& event);

const char* PhaseName(Phase phase);

}  // namespace recording_session_service

#endif  // RECORDING_SESSION_SERVICE_H_
