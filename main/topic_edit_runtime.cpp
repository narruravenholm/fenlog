#include "topic_edit_runtime.h"

#include <algorithm>
#include <mutex>

#include "epaper_ui/select_modal.h"
#include "epaper_ui/toast.h"
#include "esp_log.h"
#include "overlay_runtime.h"
#include "recording_archive_service.h"

namespace topic_edit_runtime {
namespace {

constexpr const char* kTag = "TopicEdit";

std::mutex s_mutex;
bool s_pending = false;
std::string s_recording_id = {};
std::vector<std::string> s_row_ids = {};     // topic id per checkbox row
std::vector<std::string> s_kept_ids = {};    // the entry's topics from other sections

}  // namespace

bool Show(const std::string& recording_id,
          const std::vector<std::string>& current_topic_ids,
          topic_service::Section section)
{
    if (recording_id.empty()) {
        return false;
    }
    const topic_service::Snapshot snapshot = topic_service::GetSnapshot();
    epaper_ui::SelectModalState modal = {};
    modal.multi_select = true;
    modal.title_text = "Edit topics";
    std::vector<std::string> row_ids;
    for (const topic_service::Topic& topic : snapshot.topics) {
        if (topic.section != section) {
            continue;
        }
        const bool checked = std::find(current_topic_ids.begin(), current_topic_ids.end(),
                                       topic.id) != current_topic_ids.end();
        modal.items.push_back({.label_text = topic.name, .checked = checked});
        row_ids.push_back(topic.id);
    }
    if (row_ids.empty()) {
        epaper_ui::ToastState toast = {};
        toast.visible = true;
        toast.body_text = "No topics yet - add one in Settings > Topics";
        (void)overlay_runtime::ShowToastForDuration(toast, 2500);
        return false;
    }
    std::vector<std::string> kept;
    for (const std::string& id : current_topic_ids) {
        if (std::find(row_ids.begin(), row_ids.end(), id) == row_ids.end()) {
            kept.push_back(id);
        }
    }
    modal.items.push_back({.label_text = "Close", .is_submit = true});
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_recording_id = recording_id;
        s_row_ids = std::move(row_ids);
        s_kept_ids = std::move(kept);
        s_pending = true;
    }
    const esp_err_t err = overlay_runtime::ShowSelectModal(modal);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_pending = false;
        ESP_LOGW(kTag, "Show edit topics failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

bool HandleSubmit(const std::vector<bool>& checked_items)
{
    std::string recording_id;
    std::vector<std::string> row_ids;
    std::vector<std::string> selected;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_pending) {
            return false;
        }
        s_pending = false;
        recording_id.swap(s_recording_id);
        row_ids.swap(s_row_ids);
        selected.swap(s_kept_ids);
    }
    for (size_t index = 0; index < row_ids.size() && index < checked_items.size(); ++index) {
        if (checked_items[index]) {
            selected.push_back(row_ids[index]);
        }
    }
    (void)recording_archive_service::SetRecordingTopics(recording_id, selected);
    return true;
}

}  // namespace topic_edit_runtime
