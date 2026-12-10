#pragma once

#include <string>
#include <vector>

#include "topic_service.h"

// The shared "Edit topics" multi-select (Notes, Todos, Details). Lists only the topics of one
// section, saves when the popup closes (Close or the back gesture), and keeps any topics the
// entry has from other sections.
namespace topic_edit_runtime {

// Shows the popup; false (with a toast) when the section has no topics yet.
bool Show(const std::string& recording_id,
          const std::vector<std::string>& current_topic_ids,
          topic_service::Section section);

// Handles the multi-select submit; false when this popup was not the one open.
bool HandleSubmit(const std::vector<bool>& checked_items);

}  // namespace topic_edit_runtime
