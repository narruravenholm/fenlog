#ifndef POWER_RUNTIME_H_
#define POWER_RUNTIME_H_

// Battery-board rules (Fenlog design, section 13) that need app state: CPU frequency scaling,
// the "may we sync now?" rule, and the hourly battery log on the SD card.
namespace power_runtime {

// Configures dynamic frequency scaling (80-240 MHz) when CONFIG_PM_ENABLE is set, and starts the
// hourly battery log. Call after power_service and storage_service are up.
void Init();

// Network work (transcription retries, sync bursts) is allowed only while unlocked and with at
// least 15 % battery (or on USB power).
bool SyncAllowed();

// Appends one CSV line per boot to fenlog/boot.csv: epoch, reset reason, and the light-sleep
// step the previous boot reached, so a reset while locked can be traced without a console.
void RecordBoot(const char* reset_reason);

}  // namespace power_runtime

#endif  // POWER_RUNTIME_H_
