#include "recording_session_service.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

#include "esp_log.h"
#include "esp_timer.h"
#include "chroninkle_task_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gemini_service.h"
#include "recording_auto_file.h"
#include "storage_service.h"
#include "system_sound_service.h"
#include "topic_service.h"

namespace recording_session_service {
namespace {

constexpr const char* kTag = "RecordingSession";
constexpr const char* kIdleStatus = "Hold POWER to record";
constexpr const char* kArmedStatus = "Keep holding to record";
constexpr const char* kRecordingStatus = "Recording";
constexpr const char* kStartCueStatus = "Starting recording";
constexpr const char* kStopCueStatus = "Finishing recording";
constexpr const char* kSavingStatus = "Saving recording";
constexpr const char* kTranscribingStatus = "Transcribing recording";
// Saved while another take was still being transcribed; the retry queue picks it up next.
constexpr const char* kQueuedStatus = "Saved - transcribes next";
constexpr const char* kSavedWithoutTranscriptStatus =
    "Recording saved without transcription";
constexpr const char* kDiscardedStatus = "Recording discarded";
constexpr const char* kAddingTopicStatus = "Adding topic";
constexpr uint32_t kMinTranscriptionDurationMs = 500;
constexpr uint32_t kFallbackAudioSampleRateHz = 24000;
constexpr size_t kSignalWindowSamples = 240;
constexpr int32_t kSpeechPeakThreshold = 700;
constexpr size_t kMinSpeechWindows = 3;

// Indexes into kTagOptions. The "Save to" popup shows the first four; Topic is reached only
// through "+ Add by voice".
constexpr int kNoteTagIndex = 0;
constexpr int kTaskTagIndex = 1;
constexpr int kShoppingTagIndex = 2;

constexpr std::array<TagOption, 5> kTagOptions = {{
    {.tag = recording_archive_service::RecordingTag::kNote, .label_text = "Note"},
    {.tag = recording_archive_service::RecordingTag::kTask, .label_text = "Todo"},
    {.tag = recording_archive_service::RecordingTag::kShopping, .label_text = "Shopping"},
    {.label_text = "Discard", .is_discard = true},
    {.label_text = "Topic", .is_topic = true},
}};


struct GuardrailResult {
    bool accepted = false;
    const char* error_code = "";
    const char* status_message = "";
};

std::mutex s_mutex;
EventHandler s_event_handler = nullptr;
void* s_event_context = nullptr;
bool s_initialized = false;
Snapshot s_snapshot = {};
// True while a take started here (live or re-transcribe) is with the transcriber.
bool s_live_transcribing = false;
std::string s_pending_recording_id = {};
// Where the current take was started, and how its transcript is filed afterwards.
Origin s_take_origin = Origin::kAuto;
recording_auto_file::Mode s_pending_file_mode = recording_auto_file::Mode::kAuto;
recording_archive_service::RecordingTag s_pending_file_tag =
    recording_archive_service::RecordingTag::kNote;
recording_auto_file::Mode s_next_file_mode = recording_auto_file::Mode::kFixed;
std::atomic<int64_t> s_topic_capture_armed_us{0};
std::atomic<int> s_topic_capture_section{0};
bool s_topic_capture_pending = false;  // the current take started inside the topic window
// Voice-topic job state for the topic list's pending row (not reset when the session idles).
std::atomic<int> s_topic_job_state{static_cast<int>(TopicActionState::kNone)};
std::atomic<int> s_topic_job_section{0};
recording_service::RecordedClipPtr s_failed_topic_clip = {};  // kept for a manual retry

// Cue tokens make a late callback harmless: every cue we queue bumps the token, so a
// result that arrives after the session has moved on (cancel, failure, a new recording)
// no longer matches and is dropped instead of driving a stale transition.
uint32_t s_cue_token = 0;
// Live Wi-Fi connectivity, pushed in from app_shell (mirrors gemini_service/timezone_service's
// SetNetworkState/SetNetworkConnected hooks). gemini_service's `ready` flag alone reflects
// "configured and has authenticated at some point" -- it does not reset on a later
// disconnect -- so it has to be combined with this to actually mean "reachable right now".
std::atomic<bool> s_network_connected{false};
// Set when BOOT is released before the start cue finishes; consumed by HandleStartCueResult.
bool s_finish_pending_after_start_cue = false;

uint32_t ResolveClipDurationMs(const recording_service::RecordedClip& clip, uint32_t duration_ms)
{
    if (duration_ms > 0) {
        return duration_ms;
    }
    return clip.sample_rate_hz() > 0
               ? clip.duration_ms()
               : static_cast<uint32_t>((clip.sample_count() * 1000ULL) /
                                       kFallbackAudioSampleRateHz);
}

GuardrailResult ValidateClip(const recording_service::RecordedClip& clip, uint32_t duration_ms)
{
    if (clip.empty()) {
        return {
            .accepted = false,
            .error_code = "empty_audio",
            .status_message = "Recording too short",
        };
    }

    const uint32_t resolved_duration_ms = ResolveClipDurationMs(clip, duration_ms);
    if (resolved_duration_ms < kMinTranscriptionDurationMs) {
        return {
            .accepted = false,
            .error_code = "recording_too_short",
            .status_message = "Recording too short",
        };
    }

    size_t speech_windows = 0;
    size_t window_fill = 0;
    int32_t window_peak = 0;
    auto finish_window = [&]() -> bool {
        if (window_fill == 0) {
            return false;
        }
        if (window_peak >= kSpeechPeakThreshold) {
            ++speech_windows;
            if (speech_windows >= kMinSpeechWindows) {
                return true;
            }
        }
        window_fill = 0;
        window_peak = 0;
        return false;
    };

    bool accepted = false;
    clip.ForEachChunk([&](const int16_t* chunk_data, size_t chunk_size) {
        if (accepted || chunk_data == nullptr) {
            return;
        }
        for (size_t index = 0; index < chunk_size; ++index) {
            int32_t amplitude = chunk_data[index];
            if (amplitude < 0) {
                amplitude = -amplitude;
            }
            window_peak = std::max(window_peak, amplitude);
            ++window_fill;
            if (window_fill >= kSignalWindowSamples && finish_window()) {
                accepted = true;
                break;
            }
        }
    });
    if (!accepted && finish_window()) {
        accepted = true;
    }

    if (accepted) {
        return {
            .accepted = true,
            .error_code = "",
            .status_message = "",
        };
    }

    return {
        .accepted = false,
        .error_code = "recording_too_quiet",
        .status_message = "No speech detected",
    };
}

BlockedReason EvaluateBlockedReason(const Context& context)
{
    if (context.lock_screen_active) {
        return BlockedReason::kLockScreenActive;
    }
    if (context.overlay_visible) {
        return BlockedReason::kOverlayVisible;
    }
    if (storage_service::IsWriteBusy()) {
        return BlockedReason::kStorageBusy;
    }
    if (!recording_service::IsInitialized()) {
        return BlockedReason::kRecorderUnavailable;
    }
    // Any other take is queued while a transcription runs; only a topic take (it becomes the
    // topic name as soon as its transcript lands) waits for the transcriber.
    if (context.origin == Origin::kTopic &&
        transcription_service::GetSnapshot().request_in_flight) {
        return BlockedReason::kTranscriptionInFlight;
    }
    return BlockedReason::kNone;
}

const char* BlockedReasonStatusMessage(BlockedReason reason)
{
    switch (reason) {
        case BlockedReason::kLockScreenActive:
            return "Unlock to record";
        case BlockedReason::kOverlayVisible:
            return "Close the current dialog";
        case BlockedReason::kStorageBusy:
            return "Wait for SD activity to finish";
        case BlockedReason::kRecorderUnavailable:
            return "Recorder unavailable";
        case BlockedReason::kTranscriptionInFlight:
            return "Wait for transcription to finish";
        case BlockedReason::kNone:
        default:
            return "";
    }
}

void ResetToIdleLocked()
{
    s_snapshot.allowed = true;
    s_snapshot.blocked_reason = BlockedReason::kNone;
    s_snapshot.phase = Phase::kIdle;
    s_snapshot.has_clip = false;
    s_snapshot.clip_saved = false;
    s_snapshot.transcript_saved = false;
    s_snapshot.last_topic_action = TopicActionState::kNone;
    s_snapshot.request_in_flight = false;
    s_snapshot.recorded_samples = 0;
    s_snapshot.duration_ms = 0;
    s_snapshot.input_level_percent = 0;
    s_snapshot.stop_reason = recording_service::StopReason::kNone;
    s_snapshot.last_saved_recording_id.clear();
    s_snapshot.last_saved_recording_path.clear();
    s_snapshot.last_saved_transcript_path.clear();
    s_snapshot.last_transcript.clear();
    s_snapshot.last_error_code.clear();
    s_snapshot.last_error_message.clear();
    s_snapshot.last_status_message = kIdleStatus;
    if (!s_live_transcribing) {
        // A take still with the transcriber keeps its id, so its transcript is attached.
        s_pending_recording_id.clear();
    }
    // Invalidate any cue callback still in flight, so a late result cannot resurrect a
    // session that was just cancelled.
    ++s_cue_token;
    s_finish_pending_after_start_cue = false;
}

void SyncRecordingStateLocked(const recording_service::UiState& state)
{
    s_snapshot.initialized = state.initialized;
    s_snapshot.recorded_samples = state.recorded_samples;
    s_snapshot.duration_ms = state.duration_ms;
    s_snapshot.max_recording_ms = state.max_recording_ms;
    s_snapshot.input_level_percent = state.input_level_percent;
    s_snapshot.stop_reason = state.stop_reason;
    s_snapshot.has_clip = state.has_clip;
}

void NotifyLocked()
{
    EventHandler handler = s_event_handler;
    void* context = s_event_context;
    if (handler == nullptr) {
        return;
    }

    const Event event = {
        .snapshot = s_snapshot,
    };
    handler(event, context);
}

// Every route out of the stop cue lands here, whether the cue completed or failed. There is
// no on-device playback of the take and no save-as menu any more ("the AI files it"): the take is
// saved as a Note right away, and recording_auto_file re-tags it once the transcript exists.
void AdvanceToTagSelection(const char* reason)
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (s_snapshot.phase != Phase::kStopCue) {
            return;
        }
        s_snapshot.phase = Phase::kAwaitingTagSelection;
        s_snapshot.last_error_code.clear();
        s_snapshot.last_error_message.clear();
        // Home / Lock screen: ask where it belongs (app_shell shows the "Save to" popup).
        if (s_take_origin == Origin::kAsk && !s_topic_capture_pending) {
            ESP_LOGI(kTag, "Take finished on Home/Lock, asking where it goes (%s)", reason);
            s_snapshot.asks_destination = true;
            NotifyLocked();
            return;
        }
        s_snapshot.asks_destination = false;
    }
    // "+ Add by voice" on the topic list armed this take as a new topic.
    if (ConsumeTopicCaptureArmed()) {
        (void)SubmitTagSelection(TopicOptionIndex());
        return;
    }
    int index = kNoteTagIndex;
    s_next_file_mode = recording_auto_file::Mode::kHint;
    switch (s_take_origin) {
        case Origin::kTask:
            index = kTaskTagIndex;
            break;
        case Origin::kShopping:
            index = kShoppingTagIndex;
            break;
        case Origin::kNote:
            break;
        default:
            s_next_file_mode = recording_auto_file::Mode::kAuto;
            break;
    }
    ESP_LOGI(kTag, "Saving take as %s, AI files it (%s)",
             std::string(kTagOptions[static_cast<size_t>(index)].label_text).c_str(), reason);
    (void)SubmitTagSelection(index);
}

// Fires once the stop cue has finished (or failed); the tag menu follows right away.
void HandleStopCueResult(uint32_t token, SoundCuePlaybackResult result)
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (token != s_cue_token || s_snapshot.phase != Phase::kStopCue) {
            return;
        }
    }
    AdvanceToTagSelection(result == SoundCuePlaybackResult::kCompleted
                              ? "stop cue finished"
                              : "stop cue did not complete");
}

void HandleStartCueResult(uint32_t token, SoundCuePlaybackResult)
{
    bool finish_now = false;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        // The cue is cosmetic: capture is already running underneath it, so even a failed
        // cue just moves the UI on rather than aborting the take.
        if (token != s_cue_token || s_snapshot.phase != Phase::kStartCue) {
            return;
        }
        finish_now = s_finish_pending_after_start_cue;
        s_finish_pending_after_start_cue = false;
        if (finish_now) {
            s_snapshot.phase = Phase::kSaving;
            s_snapshot.last_status_message = "Preparing recording";
        } else {
            s_snapshot.phase = Phase::kRecording;
            s_snapshot.last_status_message = kRecordingStatus;
        }
        NotifyLocked();
    }

    if (finish_now) {
        (void)recording_service::Finish();
    }
}

void MarkBlockedLocked(BlockedReason reason)
{
    s_snapshot.allowed = false;
    s_snapshot.blocked_reason = reason;
    s_snapshot.last_status_message = BlockedReasonStatusMessage(reason);
    s_snapshot.last_error_code.clear();
    s_snapshot.last_error_message.clear();
}

std::string TrimWhitespace(const std::string& text)
{
    const size_t start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return {};
    }
    const size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(start, end - start + 1);
}

// Distills a spoken transcript ("this one's for the kitchen renovation project") into a short
// topic name via a second, cheap Gemini call -- falls back to the raw transcript if that call
// fails, since a slightly verbose name beats an empty one.
std::string ExtractTopicName(const std::string& transcript)
{
    const std::string prompt =
        "Extract a short topic or project name from this spoken phrase, using as few words as "
        "possible -- if the phrase is already just one or two words, use exactly those words "
        "and do not add any others. Never invent or infer additional words that weren't said. "
        "At most 4 words, title case, no punctuation. Respond with only the name, nothing "
        "else.\n\n" +
        transcript;
    const gemini_service::TextResult result = gemini_service::GenerateText(prompt);
    if (result.success && !result.text.empty()) {
        return TrimWhitespace(result.text);
    }
    return TrimWhitespace(transcript);
}

// Runs on gemini_service's shared worker task, queued by SubmitTagSelection's is_topic branch.
void ProcessTopicFromRecording(recording_service::RecordedClipPtr clip)
{
    std::string name;
    if (clip && !clip->empty()) {
        // One quiet retry: a single dropped request should not cost the user the take.
        for (int attempt = 0; attempt < 2 && name.empty(); ++attempt) {
            const gemini_service::TranscriptionResult transcription =
                gemini_service::Transcribe(*clip);
            if (transcription.success && !transcription.transcript.empty()) {
                name = ExtractTopicName(transcription.transcript);
            }
        }
    }

    const int section = s_topic_job_section.load(std::memory_order_relaxed);
    const std::string created_id = name.empty() ? std::string() : topic_service::Create(
        name, static_cast<topic_service::Section>(section));

    std::lock_guard<std::mutex> lock(s_mutex);
    if (!created_id.empty()) {
        s_failed_topic_clip.reset();
        s_topic_job_state.store(static_cast<int>(TopicActionState::kSucceeded));
        s_snapshot.last_topic_action = TopicActionState::kSucceeded;
        s_snapshot.last_status_message = "Added as topic: " + name;
    } else {
        // Keep the clip so the topic list's "Couldn't catch a name" row can retry it.
        s_failed_topic_clip = std::move(clip);
        s_topic_job_state.store(static_cast<int>(TopicActionState::kFailed));
        s_snapshot.last_topic_action = TopicActionState::kFailed;
        s_snapshot.last_status_message = "Couldn't catch a topic name";
    }
    clip.reset();
    NotifyLocked();
}

}  // namespace

esp_err_t Init()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (s_initialized) {
        return ESP_OK;
    }

    s_initialized = true;
    s_snapshot.initialized = recording_service::IsInitialized();
    s_snapshot.max_recording_ms = recording_service::GetUiState().max_recording_ms;
    ResetToIdleLocked();
    return ESP_OK;
}

void SetEventHandler(EventHandler handler, void* context)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_event_handler = handler;
    s_event_context = context;
}

Snapshot GetSnapshot()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_snapshot;
}

void SetNetworkConnected(bool connected)
{
    s_network_connected.store(connected, std::memory_order_relaxed);
}

const std::array<TagOption, 5>& TagOptions()
{
    return kTagOptions;
}

void ArmTopicCapture(topic_service::Section section)
{
    s_topic_capture_section.store(static_cast<int>(section), std::memory_order_relaxed);
    s_topic_capture_armed_us.store(esp_timer_get_time(), std::memory_order_relaxed);
}

void DisarmTopicCapture()
{
    s_topic_capture_armed_us.store(0, std::memory_order_relaxed);
}

TopicActionState TopicCaptureState(topic_service::Section* section)
{
    if (section != nullptr) {
        *section = static_cast<topic_service::Section>(
            s_topic_job_section.load(std::memory_order_relaxed));
    }
    return static_cast<TopicActionState>(s_topic_job_state.load(std::memory_order_relaxed));
}

bool RetryFailedTopicCapture()
{
    recording_service::RecordedClipPtr clip;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_failed_topic_clip ||
            s_topic_job_state.load() != static_cast<int>(TopicActionState::kFailed)) {
            return false;
        }
        clip = s_failed_topic_clip;
        s_failed_topic_clip.reset();
        s_topic_job_state.store(static_cast<int>(TopicActionState::kInProgress));
        s_snapshot.last_topic_action = TopicActionState::kInProgress;
        s_snapshot.last_status_message = kAddingTopicStatus;
        NotifyLocked();
    }
    gemini_service::RunOnWorker(
        [clip]() mutable { ProcessTopicFromRecording(std::move(clip)); });
    return true;
}

bool ConsumeTopicCaptureArmed()
{
    const bool pending = s_topic_capture_pending;
    s_topic_capture_pending = false;
    s_topic_capture_armed_us.store(0, std::memory_order_relaxed);
    return pending;
}

int TopicOptionIndex()
{
    for (size_t index = 0; index < kTagOptions.size(); ++index) {
        if (kTagOptions[index].is_topic) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

bool BeginArchivedTranscription(const std::string& recording_id)
{
    if (Init() != ESP_OK || recording_id.empty()) {
        return false;
    }

    // Reuse the recording->transcription pipeline for an already-archived clip: load its WAV
    // back into memory, hand it to the same transcription service, and let the existing
    // HandleTranscriptionEvent path save the transcript and drive the toasts.
    if (transcription_service::GetSnapshot().request_in_flight) {
        return false;  // a recording or another re-transcribe is already running
    }

    recording_service::RecordedClipPtr clip = recording_archive_service::LoadClip(recording_id);
    if (!clip || clip->empty()) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.phase = Phase::kFailed;
        s_snapshot.request_in_flight = false;
        s_snapshot.last_status_message = "Couldn't load recording audio";
        s_snapshot.last_error_code = "clip_load_failed";
        s_snapshot.last_error_message = "Failed to read WAV from SD";
        NotifyLocked();
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.clip_saved = true;  // the recording already lives on SD
        s_snapshot.transcript_saved = false;
        s_pending_recording_id = recording_id;
    }

    if (transcription_service::BeginTranscription(clip)) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.phase = Phase::kTranscribing;
        s_live_transcribing = true;
        s_snapshot.request_in_flight = true;
        s_snapshot.last_status_message = kTranscribingStatus;
        s_snapshot.last_error_code.clear();
        s_snapshot.last_error_message.clear();
        NotifyLocked();
        return true;
    }

    // Couldn't start (e.g. Gemini not ready): surface the transcription error as a failure.
    const transcription_service::Snapshot ts = transcription_service::GetSnapshot();
    std::lock_guard<std::mutex> lock(s_mutex);
    s_snapshot.phase = Phase::kFailed;
    s_snapshot.request_in_flight = false;
    s_snapshot.last_status_message =
        ts.last_status_message.empty() ? "Transcription unavailable" : ts.last_status_message;
    s_snapshot.last_error_code = ts.last_error_code;
    s_snapshot.last_error_message = ts.last_error_message;
    s_pending_recording_id.clear();
    NotifyLocked();
    return false;
}

bool HandlePowerPressDown(const Context& context)
{
    if (Init() != ESP_OK) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        // No new take while the previous one is still being cued or resolved.
        // A take still transcribing does not block: the next one is queued.
        if (s_snapshot.phase == Phase::kStartCue || s_snapshot.phase == Phase::kStopCue ||
            s_snapshot.phase == Phase::kAwaitingTagSelection) {
            return false;
        }

        const BlockedReason blocked_reason = EvaluateBlockedReason(context);
        if (blocked_reason != BlockedReason::kNone) {
            MarkBlockedLocked(blocked_reason);
            NotifyLocked();
            return false;
        }
    }

    const esp_err_t err = recording_service::Arm();
    std::lock_guard<std::mutex> lock(s_mutex);
    if (err != ESP_OK) {
        s_snapshot.phase = Phase::kFailed;
        s_snapshot.allowed = false;
        s_snapshot.blocked_reason = BlockedReason::kRecorderUnavailable;
        s_snapshot.last_status_message = "Recorder unavailable";
        s_snapshot.last_error_code = "record_arm_failed";
        s_snapshot.last_error_message = esp_err_to_name(err);
        NotifyLocked();
        return false;
    }

    ResetToIdleLocked();
    s_snapshot.phase = Phase::kArmed;
    s_snapshot.allowed = true;
    s_snapshot.last_status_message = kArmedStatus;
    NotifyLocked();
    return true;
}

bool HandlePowerLongPressStart(const Context& context)
{
    if (Init() != ESP_OK) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const BlockedReason blocked_reason = EvaluateBlockedReason(context);
        if (blocked_reason != BlockedReason::kNone) {
            MarkBlockedLocked(blocked_reason);
            NotifyLocked();
            return false;
        }
        if (s_snapshot.phase != Phase::kArmed) {
            return false;
        }
        s_take_origin = context.origin;
        // A take recorded on a topic list becomes a topic of that list (no button, no timer).
        s_topic_capture_pending = context.origin == Origin::kTopic;
        if (s_topic_capture_pending) {
            s_topic_capture_section.store(static_cast<int>(context.topic_section),
                                          std::memory_order_relaxed);
        }
    }

    // Capture starts before the cue, not after it: waiting for the cue to finish would
    // swallow the first word. The cue overlaps the opening moments of the take.
    const esp_err_t err = recording_service::Start(recording_service::StartMode::kFresh);
    uint32_t cue_token = 0;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (err != ESP_OK) {
            s_snapshot.phase = Phase::kFailed;
            s_snapshot.last_status_message = "Recording failed to start";
            s_snapshot.last_error_code = "record_start_failed";
            s_snapshot.last_error_message = esp_err_to_name(err);
            NotifyLocked();
            return false;
        }

        cue_token = ++s_cue_token;
        s_snapshot.phase = Phase::kStartCue;
        s_snapshot.last_status_message = kStartCueStatus;
        s_snapshot.last_error_code.clear();
        s_snapshot.last_error_message.clear();
        NotifyLocked();
    }

    SystemSoundService::GetInstance().PlayCue(
        SoundCue::kSpeaking, [cue_token](SoundCuePlaybackResult result) {
            HandleStartCueResult(cue_token, result);
        });
    return true;
}

bool HandlePowerPressUp(const Context&)
{
    if (Init() != ESP_OK) {
        return false;
    }

    Phase phase = Phase::kIdle;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        phase = s_snapshot.phase;
    }

    if (phase == Phase::kArmed) {
        (void)recording_service::Cancel();
        std::lock_guard<std::mutex> lock(s_mutex);
        ResetToIdleLocked();
        NotifyLocked();
        return true;
    }

    // Released while the start cue is still playing: capture is already running, but the
    // cue owns the transition out of kStartCue. Defer the finish rather than dropping it,
    // otherwise a hold barely longer than the cue would record forever.
    if (phase == Phase::kStartCue) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_finish_pending_after_start_cue = true;
        return true;
    }

    if (phase != Phase::kRecording) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.phase = Phase::kSaving;
        s_snapshot.last_status_message = "Preparing recording";
        NotifyLocked();
    }
    (void)recording_service::Finish();
    return true;
}

bool SubmitTagSelection(int selected_index)
{
    if (Init() != ESP_OK) {
        return false;
    }

    if (selected_index < 0 || selected_index >= static_cast<int>(kTagOptions.size())) {
        return false;
    }

    ESP_LOGI(kTag,
             "Recording tag selection submitted: index=%d label=%.*s",
             selected_index,
             static_cast<int>(kTagOptions[static_cast<size_t>(selected_index)].label_text.size()),
             kTagOptions[static_cast<size_t>(selected_index)].label_text.data());

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (s_snapshot.phase != Phase::kAwaitingTagSelection) {
            return false;
        }
    }

    if (kTagOptions[static_cast<size_t>(selected_index)].is_discard) {
        recording_service::DiscardClip();
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.phase = Phase::kComplete;
        s_snapshot.has_clip = false;
        s_snapshot.clip_saved = false;
        s_snapshot.transcript_saved = false;
        s_snapshot.last_status_message = kDiscardedStatus;
        s_snapshot.last_error_code.clear();
        s_snapshot.last_error_message.clear();
        NotifyLocked();
        return true;
    }

    if (kTagOptions[static_cast<size_t>(selected_index)].is_topic) {
        // Never archived -- transcribed straight from the in-memory clip and distilled into a
        // topic name on gemini_service's worker task (Transcribe/GenerateText are blocking HTTP
        // calls and must not run on the caller's task). The clip is handed to the worker job and
        // discarded from recording_service immediately after, same as the normal transcribe path
        // does right after transcription_service::BeginTranscription accepts a clip.
        recording_service::RecordedClipPtr clip = recording_service::GetRecordedClip();
        recording_service::DiscardClip();
        s_topic_job_section.store(s_topic_capture_section.load(std::memory_order_relaxed));
        s_topic_job_state.store(static_cast<int>(TopicActionState::kInProgress));
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_failed_topic_clip.reset();
            s_snapshot.phase = Phase::kComplete;
            s_snapshot.has_clip = false;
            s_snapshot.clip_saved = false;
            s_snapshot.transcript_saved = false;
            s_snapshot.last_topic_action = TopicActionState::kInProgress;
            s_snapshot.last_status_message = kAddingTopicStatus;
            s_snapshot.last_error_code.clear();
            s_snapshot.last_error_message.clear();
            NotifyLocked();
        }
        gemini_service::RunOnWorker(
            [clip]() mutable { ProcessTopicFromRecording(std::move(clip)); });
        return true;
    }

    recording_service::RecordedClipPtr clip = recording_service::GetRecordedClip();
    if (!clip || clip->empty()) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.phase = Phase::kFailed;
        s_snapshot.last_status_message = "Save failed";
        s_snapshot.last_error_code = "recording_missing";
        s_snapshot.last_error_message = "Recording clip was not available";
        NotifyLocked();
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.phase = Phase::kSaving;
        s_snapshot.last_status_message = kSavingStatus;
        s_snapshot.last_error_code.clear();
        s_snapshot.last_error_message.clear();
        NotifyLocked();
    }

    recording_archive_service::SaveOptions options = {};
    options.tag = kTagOptions[static_cast<size_t>(selected_index)].tag;
    // Another take is still being transcribed (live or by the retry queue): save this one as
    // pending; the queue transcribes it right after.
    bool transcriber_busy = transcription_service::GetSnapshot().request_in_flight;
    recording_auto_file::Mode file_mode = recording_auto_file::Mode::kFixed;
    {
        // A tag picked in the "Save to" popup is final; an automatic save is filed by the AI.
        std::lock_guard<std::mutex> lock(s_mutex);
        transcriber_busy = transcriber_busy || s_live_transcribing;
        file_mode = s_next_file_mode;
        s_next_file_mode = recording_auto_file::Mode::kFixed;
    }
    const bool gemini_ready = s_network_connected.load(std::memory_order_relaxed) &&
                              gemini_service::GetSnapshot().runtime.ready;
    options.pending_transcription = !gemini_ready || transcriber_busy;
    ESP_LOGI(kTag,
             "Starting archive save: tag=%s samples=%u duration_ms=%lu",
             recording_archive_service::TagName(options.tag),
             static_cast<unsigned>(clip->sample_count()),
             static_cast<unsigned long>(clip->duration_ms()));
    const recording_archive_service::SaveResult save_result =
        recording_archive_service::SaveClip(*clip, options);
    ESP_LOGI(kTag,
             "Archive save result: success=%d clip_saved=%d metadata_saved=%d id=%s wav=%s metadata=%s error=%s",
             save_result.success ? 1 : 0,
             save_result.clip_saved ? 1 : 0,
             save_result.metadata_saved ? 1 : 0,
             save_result.recording_id.empty() ? "<none>" : save_result.recording_id.c_str(),
             save_result.recording_path.empty() ? "<none>" : save_result.recording_path.c_str(),
             save_result.metadata_path.empty() ? "<none>" : save_result.metadata_path.c_str(),
             save_result.error_code.empty() ? "<none>" : save_result.error_code.c_str());

    const bool should_transcribe = save_result.clip_saved && gemini_ready && !transcriber_busy;
    ESP_LOGI(kTag,
             "Transcription decision: clip_saved=%d gemini_ready=%d should_transcribe=%d",
             save_result.clip_saved ? 1 : 0,
             gemini_ready ? 1 : 0,
             should_transcribe ? 1 : 0);

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.clip_saved = save_result.clip_saved;
        s_snapshot.transcript_saved = false;
        s_snapshot.last_saved_recording_id = save_result.recording_id;
        s_snapshot.last_saved_recording_path = save_result.recording_path;
        s_snapshot.last_saved_transcript_path = save_result.transcript_path;
        if (should_transcribe) {
            // Only the take transcribed live owns the pending slot; a queued one must not
            // take it from the take still in flight.
            s_pending_recording_id = save_result.recording_id;
            s_pending_file_mode = file_mode;
            s_pending_file_tag = options.tag;
        }
    }

    if (should_transcribe && transcription_service::BeginTranscription(clip)) {
        recording_service::DiscardClip();
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.phase = Phase::kTranscribing;
        s_live_transcribing = true;
        s_snapshot.request_in_flight = true;
        s_snapshot.last_status_message = kTranscribingStatus;
        s_snapshot.last_error_code.clear();
        s_snapshot.last_error_message.clear();
        NotifyLocked();
        return true;
    }

    if (should_transcribe) {
        ESP_LOGW(kTag,
                 "Transcription did not start after save: id=%s",
                 save_result.recording_id.empty() ? "<none>" : save_result.recording_id.c_str());
    }

    recording_service::DiscardClip();
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.request_in_flight = false;
        s_snapshot.phase = save_result.clip_saved ? Phase::kComplete : Phase::kFailed;
        s_snapshot.last_status_message = save_result.clip_saved
                                             ? (gemini_ready && transcriber_busy
                                                    ? kQueuedStatus
                                                    : kSavedWithoutTranscriptStatus)
                                             : (save_result.status_message.empty()
                                                    ? "Save failed"
                                                    : save_result.status_message);
        s_snapshot.last_error_code = save_result.error_code;
        s_snapshot.last_error_message = save_result.error_message;
        if (save_result.clip_saved && !save_result.error_code.empty()) {
            // Keep the saved result but surface the archive warning.
            s_snapshot.last_error_message = save_result.error_message;
        } else if (save_result.clip_saved) {
            s_snapshot.last_error_code.clear();
            s_snapshot.last_error_message.clear();
        }
        NotifyLocked();
    }
    return save_result.clip_saved;
}

void HandleRecordingEvent(const recording_service::Event& event)
{
    if (Init() != ESP_OK) {
        return;
    }

    recording_service::RecordedClipPtr clip = nullptr;
    bool should_show_tag_selection = false;
    GuardrailResult guardrail = {};
    bool discard_invalid_clip = false;
    bool queue_stop_cue = false;
    uint32_t cue_token = 0;

    if (event.state == recording_service::State::kClipReady && event.ui_state.has_clip) {
        clip = recording_service::GetRecordedClip();
        if (clip) {
            guardrail = ValidateClip(*clip, event.ui_state.duration_ms);
            should_show_tag_selection = guardrail.accepted;
        }
    }

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        SyncRecordingStateLocked(event.ui_state);
        s_snapshot.request_in_flight = transcription_service::GetSnapshot().request_in_flight;

        if (event.state == recording_service::State::kArmed && s_snapshot.phase == Phase::kIdle) {
            s_snapshot.phase = Phase::kArmed;
            s_snapshot.last_status_message = kArmedStatus;
        } else if (event.state == recording_service::State::kRecording) {
            // Leave kStartCue alone -- HandleStartCueResult owns that transition, and
            // overwriting it here would drop the cue phase the moment capture engages.
            if (s_snapshot.phase != Phase::kStartCue) {
                s_snapshot.phase = Phase::kRecording;
                s_snapshot.last_status_message = kRecordingStatus;
            }
        } else if (event.state == recording_service::State::kClipReady) {
            if (should_show_tag_selection) {
                // Stop cue first, then the tag menu. HandleStopCueResult
                // drives the rest; queue_stop_cue defers the PlayCue call until the lock
                // is released so the callback cannot deadlock on a fast cue.
                cue_token = ++s_cue_token;
                queue_stop_cue = true;
                s_snapshot.phase = Phase::kStopCue;
                s_snapshot.last_status_message = kStopCueStatus;
                s_snapshot.last_error_code.clear();
                s_snapshot.last_error_message.clear();
            } else {
                discard_invalid_clip = true;
                s_snapshot.phase = Phase::kFailed;
                s_snapshot.has_clip = false;
                s_snapshot.last_status_message = guardrail.status_message;
                s_snapshot.last_error_code = guardrail.error_code;
                s_snapshot.last_error_message = guardrail.status_message;
            }
        }

        NotifyLocked();
    }
    if (discard_invalid_clip) {
        recording_service::DiscardClip();
    }
    if (queue_stop_cue) {
        SystemSoundService::GetInstance().PlayCue(
            SoundCue::kInterrupt, [cue_token](SoundCuePlaybackResult result) {
                HandleStopCueResult(cue_token, result);
            });
    }
}

void HandleTranscriptionEvent(const transcription_service::Event& event)
{
    if (Init() != ESP_OK) {
        return;
    }

    bool should_attach_transcript = false;
    std::string pending_recording_id;
    std::string transcript_text;
    recording_auto_file::Mode file_mode = recording_auto_file::Mode::kAuto;
    recording_archive_service::RecordingTag file_tag = recording_archive_service::RecordingTag::kNote;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.request_in_flight = event.snapshot.request_in_flight;
        if (s_live_transcribing && !event.snapshot.request_in_flight &&
            !event.snapshot.last_transcript.empty() && !s_pending_recording_id.empty()) {
            s_live_transcribing = false;
            should_attach_transcript = true;
            pending_recording_id = s_pending_recording_id;
            transcript_text = event.snapshot.last_transcript;
            file_mode = s_pending_file_mode;
            file_tag = s_pending_file_tag;
        }
    }

    if (should_attach_transcript) {
        ESP_LOGI(kTag,
                 "Attaching transcript to saved recording: id=%s chars=%u",
                 pending_recording_id.c_str(),
                 static_cast<unsigned>(transcript_text.size()));
        const recording_archive_service::SaveResult save_result =
            recording_archive_service::SaveTranscript(pending_recording_id, transcript_text);
        if (save_result.transcript_saved) {
            recording_auto_file::FileAsync(pending_recording_id, transcript_text, file_mode,
                                           file_tag);
        }
        ESP_LOGI(kTag,
                 "Transcript save result: success=%d transcript_saved=%d metadata_saved=%d transcript=%s metadata=%s error=%s",
                 save_result.success ? 1 : 0,
                 save_result.transcript_saved ? 1 : 0,
                 save_result.metadata_saved ? 1 : 0,
                 save_result.transcript_path.empty() ? "<none>" : save_result.transcript_path.c_str(),
                 save_result.metadata_path.empty() ? "<none>" : save_result.metadata_path.c_str(),
                 save_result.error_code.empty() ? "<none>" : save_result.error_code.c_str());
        if (!save_result.transcript_saved) {
            // A transcript came back from Gemini but saving it failed (e.g. SD write) --
            // persist that as the recording's failure reason. SD I/O, so done here, outside
            // any lock.
            (void)recording_archive_service::SaveTranscriptionFailure(pending_recording_id,
                                                                       save_result.error_message);
        }
        std::lock_guard<std::mutex> lock(s_mutex);
        s_pending_recording_id.clear();
        if (s_snapshot.phase != Phase::kTranscribing) {
            // A newer take is already under way: leave its state alone.
            NotifyLocked();
            return;
        }
        s_snapshot.transcript_saved = save_result.transcript_saved;
        s_snapshot.last_saved_transcript_path = save_result.transcript_path;
        s_snapshot.last_transcript = transcript_text;
        s_snapshot.phase = Phase::kComplete;
        s_snapshot.request_in_flight = false;
        s_snapshot.last_status_message = save_result.transcript_saved
                                             ? "Transcript saved to SD"
                                             : kSavedWithoutTranscriptStatus;
        if (save_result.transcript_saved) {
            s_snapshot.last_error_code = save_result.error_code;
            s_snapshot.last_error_message = save_result.error_message;
        } else {
            s_snapshot.last_error_code = event.snapshot.last_error_code;
            s_snapshot.last_error_message = event.snapshot.last_error_message;
        }
        s_pending_recording_id.clear();
        NotifyLocked();
        return;
    }

    bool transcription_failed = false;
    std::string failed_recording_id;
    std::string failure_message;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (s_live_transcribing && !event.snapshot.request_in_flight) {
            s_live_transcribing = false;
            transcription_failed = !s_pending_recording_id.empty();
            failed_recording_id = s_pending_recording_id;
            failure_message = event.snapshot.last_error_message.empty()
                                  ? std::string("Transcription failed")
                                  : event.snapshot.last_error_message;
            s_pending_recording_id.clear();
        }
        if (s_snapshot.phase == Phase::kTranscribing && !event.snapshot.request_in_flight) {
            s_snapshot.phase = s_snapshot.clip_saved ? Phase::kComplete : Phase::kFailed;
            s_snapshot.last_status_message = s_snapshot.clip_saved
                                                 ? kSavedWithoutTranscriptStatus
                                                 : "Transcription failed";
            s_snapshot.last_error_code = event.snapshot.last_error_code;
            s_snapshot.last_error_message = event.snapshot.last_error_message;
        }
        NotifyLocked();
    }
    if (transcription_failed) {
        // The recording was already saved to SD (has_clip/clip_saved) with no transcript --
        // persist why, so it's visible later instead of only in this transient toast. SD I/O,
        // so done here, outside the lock.
        (void)recording_archive_service::SaveTranscriptionFailure(failed_recording_id,
                                                                   failure_message);
    }
}

const char* PhaseName(Phase phase)
{
    switch (phase) {
        case Phase::kArmed:
            return "armed";
        case Phase::kStartCue:
            return "start_cue";
        case Phase::kRecording:
            return "recording";
        case Phase::kStopCue:
            return "stop_cue";
        case Phase::kAwaitingTagSelection:
            return "awaiting_tag_selection";
        case Phase::kSaving:
            return "saving";
        case Phase::kTranscribing:
            return "transcribing";
        case Phase::kComplete:
            return "complete";
        case Phase::kFailed:
            return "failed";
        case Phase::kIdle:
        default:
            return "idle";
    }
}

}  // namespace recording_session_service
