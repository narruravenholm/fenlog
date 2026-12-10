#include "transcription_retry_service.h"

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "esp_log.h"
#include "esp_timer.h"
#include "chroninkle_task_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "recording_archive_service.h"
#include "recording_auto_file.h"
#include "recording_service.h"
#include "transcription_service.h"

namespace transcription_retry_service {
namespace {

constexpr const char* kTag = "TranscribeRetry";
// Per-item poll timeout: gemini_service's own HTTP transcription timeout is 30s
// (kTranscribeTimeoutMs); this leaves margin for task scheduling before giving up on one item.
constexpr int64_t kItemTimeoutUs = 40 * 1000 * 1000;
constexpr int64_t kPollIntervalMs = 250;
// Mirrors details_page_runtime's TranscribeWorker: loading a clip back off SD needs a
// generously sized stack.
constexpr uint32_t kRetryTaskStackWords = 8192;
constexpr const char* kRetryTaskName = "transcribe_retry";
// Breathing room between two queued transcriptions (rate limit, and lets the UI stay responsive).
constexpr int kBetweenItemsMs = 2500;
constexpr const char* kClipUnreadableError = "Couldn't read the saved recording";

std::mutex s_mutex;
Snapshot s_snapshot = {};
EventHandler s_event_handler = nullptr;
void* s_event_context = nullptr;
std::atomic<bool> s_batch_in_flight{false};
std::atomic<bool> s_initialized{false};
std::atomic<bool> s_include_failed{false};

// A recording the queue should transcribe: flagged pending, or (include_failed) one whose last
// attempt failed but whose audio is still there.
bool NeedsTranscript(const recording_archive_service::RecordingEntry& entry, bool include_failed)
{
    if (entry.metadata.pending_transcription) {
        return true;
    }
    return include_failed && !entry.metadata.has_transcript && entry.has_audio_file &&
           !entry.metadata.archived &&
           entry.metadata.last_transcription_error != kClipUnreadableError;
}

void NotifyLocked()
{
    EventHandler handler = s_event_handler;
    void* context = s_event_context;
    if (handler == nullptr) {
        return;
    }
    const Event event = {.snapshot = s_snapshot};
    handler(event, context);
}

// Retries a single archived recording: load its clip off SD, submit it for transcription, and
// poll transcription_service for completion. Deliberately does not go through
// recording_session_service::BeginArchivedTranscription -- that shares a single-slot phase
// machine with the live recording UI flow, and a background batch running alongside a user
// press-and-hold would corrupt it. This function only touches recording_archive_service and
// transcription_service directly, using transcription_service's own request_in_flight guard as
// the sole serialization point.
bool RetryOne(const std::string& recording_id)
{
    // Something else holds the single transcription slot (most likely a live take): wait for
    // it -- recordings are a queue, each one gets its turn.
    const int64_t busy_deadline_us = esp_timer_get_time() + kItemTimeoutUs;
    while (transcription_service::GetSnapshot().request_in_flight) {
        if (esp_timer_get_time() > busy_deadline_us) {
            ESP_LOGW(kTag, "Retry for %s: transcriber still busy, left pending",
                     recording_id.c_str());
            return false;  // stays pending; the next trigger tries again
        }
        vTaskDelay(pdMS_TO_TICKS(kPollIntervalMs));
    }

    recording_service::RecordedClipPtr clip = recording_archive_service::LoadClip(recording_id);
    if (!clip || clip->empty()) {
        ESP_LOGW(kTag, "Skipping retry for %s: clip load failed", recording_id.c_str());
        recording_archive_service::ClearPendingTranscription(recording_id);
        recording_archive_service::SaveTranscriptionFailure(recording_id, kClipUnreadableError);
        return false;
    }

    if (!transcription_service::BeginTranscription(clip)) {
        ESP_LOGW(kTag, "Skipping retry for %s: BeginTranscription refused", recording_id.c_str());
        recording_archive_service::ClearPendingTranscription(recording_id);
        recording_archive_service::SaveTranscriptionFailure(recording_id,
                                                             "Transcription couldn't start");
        return false;
    }

    const int64_t deadline_us = esp_timer_get_time() + kItemTimeoutUs;
    while (transcription_service::GetSnapshot().request_in_flight) {
        if (esp_timer_get_time() > deadline_us) {
            ESP_LOGW(kTag, "Retry for %s timed out waiting for transcription", recording_id.c_str());
            recording_archive_service::ClearPendingTranscription(recording_id);
            recording_archive_service::SaveTranscriptionFailure(recording_id,
                                                                 "Transcription timed out");
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(kPollIntervalMs));
    }

    const transcription_service::Snapshot result = transcription_service::GetSnapshot();
    if (!result.last_error_code.empty() || result.last_transcript.empty()) {
        ESP_LOGW(kTag, "Retry for %s failed: error=%s", recording_id.c_str(),
                 result.last_error_code.empty() ? "<empty transcript>" : result.last_error_code.c_str());
        recording_archive_service::ClearPendingTranscription(recording_id);
        recording_archive_service::SaveTranscriptionFailure(
            recording_id, result.last_error_message.empty() ? "Transcription failed"
                                                             : result.last_error_message);
        return false;
    }

    const recording_archive_service::SaveResult save_result =
        recording_archive_service::SaveTranscript(recording_id, result.last_transcript);
    if (!save_result.transcript_saved) {
        ESP_LOGW(kTag, "Retry for %s: transcript save failed", recording_id.c_str());
        recording_archive_service::ClearPendingTranscription(recording_id);
        recording_archive_service::SaveTranscriptionFailure(recording_id,
                                                             save_result.error_message);
        return false;
    }

    recording_auto_file::FileAsync(recording_id, result.last_transcript);
    ESP_LOGI(kTag, "Retry succeeded for %s", recording_id.c_str());
    return true;  // SaveTranscript already clears pending_transcription on success.
}

// Runs on its own dedicated one-shot task -- deliberately NOT on gemini_service's shared
// worker task (see gemini_service::RunOnWorker). RetryOne blocks waiting for each item's
// transcription to finish, but BeginTranscription's actual HTTP work is itself queued onto
// that shared worker; if this batch ran there too, RetryOne's wait would block the very
// task needed to run the work it's waiting on, and every item would time out. Running this
// loop elsewhere lets the shared worker process each queued transcription immediately, while
// BeginTranscription's own request_in_flight guard (set synchronously before it enqueues
// anything) still keeps this from ever running concurrently with a live user transcription.
void RunTranscriptionRetryJob()
{
    esp_err_t status = ESP_OK;
    const std::vector<recording_archive_service::RecordingEntry> entries =
        recording_archive_service::ListRecordings(&status);

    int attempted = 0;
    int succeeded = 0;
    int failed = 0;
    // Takes recorded while the batch runs are pending too: keep going until a pass finds none.
    std::vector<recording_archive_service::RecordingEntry> list = entries;
    // Failed ones only in the first pass: a second failure waits for the next Sync / re-check.
    bool include_failed = s_include_failed.load(std::memory_order_relaxed);
    for (int pass = 0; pass < 8 && status == ESP_OK; ++pass) {
        int pass_attempted = 0;
        for (const auto& entry : list) {
            if (!NeedsTranscript(entry, include_failed)) {
                continue;
            }
            if (attempted > 0) {
                vTaskDelay(pdMS_TO_TICKS(kBetweenItemsMs));  // one at a time, with a pause
            }
            pass_attempted++;
            attempted++;
            if (RetryOne(entry.recording_id)) {
                succeeded++;
            } else {
                failed++;
            }
        }
        if (pass_attempted == 0 ||
            recording_archive_service::GetSnapshot().pending_transcription_count == 0) {
            break;
        }
        include_failed = false;
        list = recording_archive_service::ListRecordings(&status);
    }
    if (status != ESP_OK) {
        ESP_LOGW(kTag, "Retry batch aborted: archive listing failed (%s)", esp_err_to_name(status));
    }

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.batch_in_flight = false;
        s_snapshot.last_batch_attempted = attempted;
        s_snapshot.last_batch_succeeded = succeeded;
        s_snapshot.last_batch_failed = failed;
        s_snapshot.last_batch_generation++;
        NotifyLocked();
    }

    ESP_LOGI(kTag, "Retry batch complete: attempted=%d succeeded=%d failed=%d", attempted, succeeded,
             failed);
    s_batch_in_flight.store(false, std::memory_order_release);
}

void RetryTaskEntry(void*)
{
    RunTranscriptionRetryJob();
    vTaskDelete(nullptr);
}

}  // namespace

esp_err_t Init()
{
    if (s_initialized.exchange(true)) {
        return ESP_OK;
    }
    std::lock_guard<std::mutex> lock(s_mutex);
    s_snapshot.initialized = true;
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

bool HasRetryableRecordings()
{
    if (recording_archive_service::GetSnapshot().pending_transcription_count > 0) {
        return true;
    }
    esp_err_t status = ESP_OK;
    for (const auto& entry : recording_archive_service::ListRecordings(&status)) {
        if (NeedsTranscript(entry, true)) {
            return true;
        }
    }
    return false;
}

bool RetryPending(bool include_failed)
{
    if (Init() != ESP_OK) {
        return false;
    }
    // include_failed skips the cheap pre-check: the batch task itself scans the SD card (this
    // may run on the small esp_timer stack), and finishes quietly when it finds nothing.
    if (!include_failed &&
        recording_archive_service::GetSnapshot().pending_transcription_count == 0) {
        return false;
    }

    bool expected = false;
    if (!s_batch_in_flight.compare_exchange_strong(expected, true)) {
        return true;  // a batch is already running: it is being taken care of
    }
    s_include_failed.store(include_failed, std::memory_order_relaxed);

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.batch_in_flight = true;
        NotifyLocked();
    }

    const BaseType_t created = xTaskCreatePinnedToCore(
        RetryTaskEntry, kRetryTaskName, kRetryTaskStackWords, nullptr,
        chroninkle_task_config::kPriorityTranscriptionRetry, nullptr, chroninkle_task_config::kAppCore);
    if (created != pdPASS) {
        ESP_LOGW(kTag, "Retry batch task creation failed");
        s_batch_in_flight.store(false, std::memory_order_release);
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.batch_in_flight = false;
        NotifyLocked();
        return false;
    }
    return true;
}

}  // namespace transcription_retry_service
