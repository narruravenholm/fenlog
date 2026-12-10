# Changelog

All notable changes to Chroninkle (renamed from Followup at 0.6.0) are
documented here. Format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versioning follows
[Semantic Versioning](docs/versioning.md). History prior to 0.2.0 is available
via `git log`, not backfilled here.

## [Unreleased]

### Changed

- Follow-up cards: the text box is a focus stop only when it scrolls; the
  rocker scrolls it directly and moves on at its ends (FN does nothing).
  Back closes the cards. Prev/Next are greyed and skipped on the first/last
  card (no wrap). Delete removes the whole entry, not just the pin.
- A take recorded on a topic list is added there directly (no "Save to"
  popup); the list shows a "Transcribing..." row, and a "Couldn't catch a
  name" row that retries the take. The topic name is retried once quietly.
- "Transcribing recording..." toast disappears after a few seconds.
- Gemini-only Sync re-queues every recording without a transcript (failed
  ones too), one at a time with a pause; otherwise says "Sync needs a
  Fenlog server". Stuck recordings retry on their own after 5/15/30 min.
  No more "needs manual retry" toasts.
- Shopping categories page is greyed out in Gemini-only mode with a note.
- Shopping without a server: no list heading (items start under the
  title), ticked items below a light grey line.
- Books empty page: shorter frame plus a dashed "upload over the internet"
  hint (greyed without a server), per design S53.
- Long settings pages scroll all the way down on the last row and stay
  there when focus moves on to the footer.

- Gemini-only mode (no server): a take stays in the list it was recorded in;
  todos land in Unsorted (Set day plans them), shopping items stay
  uncategorized. AI topics, suggested tags and Sync are greyed out. Info
  popups explain Gemini-only behaviour and list what a server adds.
- Topics: "+ Add by voice" replaced by recording on a topic list (hint at the
  bottom); topic pages get an Info button; hub note fits Gemini-only mode.
- Every popup has Close and closes with the back gesture; Edit topics says
  "Close". Back works on all Settings subpages.
- Settings section titles are black; focused note times are black.
- Recordings queue: a new take no longer waits for the previous
  transcription; it is saved and transcribed right after.
- Edit topics lists only the topics of that list and saves on Close/back
  (the page updates at once); Todos get Edit topics instead of View details.
- The Close row of every popup has the X icon.
- Shopping without a server: one unsorted list, Tag button greyed out.
- Page changes do one clean light/dark flash (fast waveform) instead of
  several; the ghosting flush uses the fast waveform too.
- Time zone shows "Central Europe" (no underscore); the 24h switch applies
  at once.
- Features: clearer archive wording ("Move done todos to Archive", "Delete
  from Archive"); the last row scrolls the list fully down.
- Books empty state, Home "first todo" hint, lock screen PWR tab and mic icon
  position match the design.

- Design fidelity pass (1:1 to the Fenlog design canvas): new 14/16/18/21 px
  fonts, Notes cards with tag chips and suggested-tag style, Todos rail with
  times and bells, Shopping categories, Home rows with alarm bell, Settings as
  a card list with values and toggles, action/info popups (bullets + "Got it"),
  and the "Type on phone" screen and phone page.
- Lists scroll with the selection; focus moves straight from the list into
  the footer (no separate group level).
- Recording routing: inside Notes, Todos or Shopping a take is saved there
  (the AI moves it only when it clearly belongs elsewhere); on Home a
  "Save to" popup asks; elsewhere the AI decides.
- Archive settings moved from the Settings list into Features.
- Network page rebuilt to the design: Wi-Fi, "Switch automatically",
  saved network, "+ Add network" (scan + picker, password on the phone),
  Access point, Server. "No server" opens a page with the Gemini-key-only
  features, the key (Change key) and a QR to set up a server.
- Sync page shows what a server would sync, greyed out without a server.
- About shows a Changelog page; the update card is hidden (no server).
- Lock screen date without the year; bigger checkboxes.
- Onboarding, popups (long notes scroll in a text box, edit topics, info
  popups), confirm cards (shutdown, format) and fonts (arrows, dashes,
  bullets, checks) matched to the design.

### Fixed

- A take recorded on the lock screen puts the display back to sleep as soon
  as it is saved and transcribed, instead of after 3 minutes.
- Leaving USB (OTG) mode hands the USB port back to the serial console: the
  computer no longer keeps showing the card as a drive, and the COM port
  returns without a reboot.
- Waking with PWR after 15+ minutes locked no longer restarts the device: the
  PMIC interrupt pin stayed level-triggered after light sleep, so the held
  PWR line fired its interrupt without end (interrupt watchdog). Each boot is
  now logged to `fenlog/boot.csv` on the SD card with its reset reason and
  the light-sleep step it was at.
- Recording works from the lock screen and from sleep: holding the Record
  button records at once (saved as a Note); a tap still only wakes.
- Home recounts Notes / Todos / Shopping after USB (OTG) mode ends, so files
  removed on a computer no longer leave stale numbers.
- The rocker no longer stops responding after "Save to": the take is saved
  on a background task, and buttons are no longer dropped during SD writes.
- Saving a take is much faster (buffered WAV write instead of ~20 s).
- Notes / todos whose metadata file got damaged are repaired from the files
  next to them instead of vanishing from every list.
- Lock screen and power-off screen get a full refresh (no ghosting).
- "Save to" popup sits in the middle of the screen like the other popups.
- No crash when locking with the power key (its task had too little stack).
- Toasts stay readable for at least 3 s after they appear.
- Splash: the Fenlog wordmark sits right under the paw.
- "+ Add by voice" no longer turns every later recording into a topic: it
  only applies to a take started within a minute.
- Todos filed by the AI after transcription now get their day and alarm from
  the transcript (they all landed in Unsorted before).
- Line breaks in popup texts are honoured (info texts were cut and garbled).

### Added

- First setup screen ("Set up Fenlog") while nothing is configured: join the
  `Fenlog-Setup` hotspot via QR, open fenlog.local or 192.168.4.1, add Wi-Fi,
  server and time zone. Leaves on its own once Wi-Fi connects; Back skips it.
- Built-in QR code encoder (`qr_encoder`) and a QR widget for e-paper.
- Onboarding slide 5 "Your server" (server state + QR to fenlog.narru.dev) and
  an auto-sort note on slide 6.

- Todos timeline: todos are grouped by the day they are *planned* for
  (Today, Tomorrow, later days, then Unsorted), not by recording day. Saying a
  day or time while recording ("tomorrow at 9", "Freitag um 14 Uhr") sets the
  day and an alarm; "quiet"/"leise" makes the alarm silent. Open todos from
  past days carry over to Today.
- Todo alarms: a due alarm rings (loud alarms only) and shows a black card at
  the top of Todos with Done / Dismiss alarm.
- Todos footer: Archive button (switches to the archive view, showing
  "deletes in N days" per item) and Info button ("How Todos work").
- Archived todos are deleted for good after 14 days
  (`CONFIG_CHRONINKLE_TODO_ARCHIVE_KEEP_DAYS`).
- Todo popup shows the full text with day and alarm, and offers Set/Change
  day, Complete, Follow up, Alarm on/off, View details and Delete; archived
  todos offer Restore / Delete now.

### Changed

- Completed todos move to the archive after 1 day by default (was 7); the
  Settings picker gains 1 and 3 days.
- The Todos Current/Archived switch is replaced by the footer Archive button.
- Notes (Fenlog design, section 3): selecting a note opens a "Note" popup
  with the full text, "Tag - day time" and Follow up / Edit topics / Delete;
  rows show the note's tag instead of the record type; footer Home / Tag /
  Info with a "How Notes work" popup. Shared footer Archive/Info/Tag buttons
  and the select-modal body/meta text (identical to the Todos branch).

### Removed

- Notes item menu: "View details" and "Turn to task" (the AI files todos).
- Home redesign (Fenlog design, section 2): rows Follow up / Todos / Notes /
  Shopping / Reading with counts, a "Todos x/y completed" progress line, and a
  due-alarm card above the footer (`dashboard_page_runtime::SetDueAlarms`).
- Home footer **Refresh** button (Sync now): retries pending transcriptions
  and re-reads the archive. Replaces the Sticky button.
- Recordings are filed automatically: saved as a Note right after the stop
  cue, then re-tagged as a Todo by Gemini (or a small EN/DE keyword rule
  without a key) once the transcript exists (new `recording_auto_file`).

### Removed

- The save-as tag menu after recording, and the Sticky footer button on Home.
- Shopping list (Fenlog design, section 5): new `shopping` recording tag
  and screen, items grouped by category (first topic, else OTHER), FN ticks
  an item off, ticked items sink to the bottom and are deleted after a day.
  Footer Home / Tag / Info ("How Shopping works"). Home count via
  `open_shopping_count`. Footer Tag/Info buttons are byte-identical to the
  Notes branch.

### Changed

- The tag menu's "Idea" option is now "Shopping item" (Idea is archived in
  the design).
### Changed

- Follow up (Fenlog design, section 6): Home's Follow up row opens the sticky
  cards instead of a list. Cards get grey 72 px action tiles Close / Delete /
  previous / next and a "1 / 4" counter; Delete unpins the follow-up. With no
  follow-ups the card shows "All caught up - No follow-ups pinned".
- Topics (Fenlog design, section 7): tags can be "suggested by the AI" or
  "pending delete" (removed one day later, C4). The tag list shows entry
  counts and state; per-state popups Keep / Remove, Keep using / Rename /
  Pending delete, Keep using / Delete now. "+ Add by voice" turns the next
  recording into a tag. `topic_service::CreateSuggested` for the AI.
- Reading (Fenlog design, section 8): Books subfolders (listed first with
  ">", "Books > Folder" title, back goes up), display titles from file
  names ("notes-from-berlin.txt" -> "Notes From Berlin", display only), and
  a "No books yet" page with the USB copy steps. Articles stay hidden without
  a server (C16).
- Settings (Fenlog design, section 9): hub order Network, Time, Storage,
  Sounds, Topics, Features, Archive, About. Sounds is an inline On/Off
  toggle (off by default) that mutes UI sounds. Features is a checklist
  (Todos, Todo alarms, Shopping, Follow up, Books, Suggest new tags) stored
  in the new `feature_flags` component (NVS namespace "features"); Todos
  off hides the lock screen TO-DO list. The old Todos settings row is now
  "Archive".
- Text input (Fenlog design, section 10): "Type on phone" replaces the
  on-screen keyboard whenever Wi-Fi or the setup hotspot is up. New
  `phone_input_service` serves a one-field page (fenlog.local via mDNS, or
  the IP shown on screen and in a QR) that only accepts text while the screen
  is open and the 4-digit code matches. Without a network the key grid stays
  as a fallback. Adds the `espressif/mdns` managed dependency.
### Changed

- Lock & power (Fenlog design, section 11): the lock screen lists up to
  eight one-line todos under a plain "TO-DO" heading with "+N more pending"
  below, a centred sparkle "All caught up" state, and a PWR hint tab on the
  right edge. The shutdown popup is titled "Shut down?" (Cancel first).
### Changed

- Power & battery (Fenlog design, section 13): CPU frequency scaling
  80-240 MHz (`CONFIG_PM_ENABLE`; auto light sleep opt-in via
  `CHRONINKLE_PM_AUTO_LIGHT_SLEEP`), Wi-Fi modem sleep (WIFI_PS_MIN_MODEM),
  light sleep after 15 min instead of 30, no transcription retries while
  locked or below 15 % battery (caught up on unlock), no lock sound, and an
  hourly `fenlog/battery.csv` log on the SD card.
### Changed

- Design system (Fenlog design, section 14): tokens follow the Design
  master: new `layout` (480x800 frame, 16 px margins, status bar 44, footer
  at 726, content cut at 712, radius 4, borders 2/1) and `popup` (400 wide,
  8 px shadow) groups; pill toggles 60x30 with a 22 px knob, 6 px progress
  bars and scrollbar thumbs, black scrollbar thumb on a light-grey track,
  36 px footer icons.
### Changed

- Branding (Fenlog design, section 15): remaining visible "Chroninkle" text
  is now "Fenlog": About credits (Chroninkle by mach1na, Followup by ALXV
  Labs, GPLv3), the setup portal page title/logo text (webserver source; the
  portal bundle in `components/wifi_service/portal/` must be rebuilt with
  `npm run build` and copied), the boot log line and the user manual.
  Splash, onboarding and hotspot name are covered by section 1.

### Removed

- On-device playback of recordings. After a recording, the tag menu opens
  right after the stop cue instead of replaying the take first. The
  "Play recording" option is gone from the Notes, Todos and Follow-up menus,
  and Details no longer has a Play button.

### Changed

- Setup hotspot is named `Fenlog-Setup` (no MAC suffix).
- Splash shows the Fenlog paw and wordmark, "Based on" Followup.
- Onboarding texts say Fenlog.
- The screen flashes far less: opening a page, going back Home, unlocking and
  picking the device up now redraw with a quiet partial refresh. The periodic
  clean-up flash waits for 15 s of idle or runs right before the display
  sleeps, instead of firing half a second after normal page changes.
- Recordings without a transcript now show "Transcribing..." with a refresh
  icon instead of "Audio only" (lists, Follow-up, lock screen and Details).

## [1.0.0] - 2026-09-24

This is the last planned release before v2, a complete front-end rewrite
(dropping the current text-driven copy for a graphical, icon-based
interface — see `docs/todo.md`). 1.0 marks this as the stable baseline the
v1 UI settles on before that rewrite starts.

### Added

- A new **About** page under Settings, showing the installed firmware
  version and an acknowledgment of the original Followup project (by ALXV
  Labs) this device builds on.

### Changed

- Finished the in-repo Followup → Chroninkle rename: the ESP-IDF project
  name, the `CONFIG_FOLLOWUP_*` → `CONFIG_CHRONINKLE_*` Kconfig namespace
  (including the Wi-Fi setup hotspot's default name, now
  `Chroninkle-XXXXXX`), the `followup_task_config` → `chroninkle_task_config`
  FreeRTOS task table, remaining source comments/log strings/onboarding
  copy, the `webserver/` setup portal, and the internal docs. Only the
  GitHub repository name remains, tracked separately in `docs/todo.md`.
- Screen navigation now uses a quick partial refresh instead of the slow,
  flashy full-screen waveform for almost every transition. Only going to
  the Home screen and locking/shutting down still do a full refresh; the
  existing idle-deferred ghost-clear flush (`EpaperPanel::NeedsGhostingFlush`)
  keeps ghosting in check automatically as partials become far more
  frequent.

### Fixed

- The AXP2101's emergency 6-second PWR hold now explicitly forces
  power-off (`Axp2101Driver::setLongPressPowerOFF()`, register 0x22 bit 0)
  instead of relying on the chip's unverified factory default, which could
  have been "restart" instead of "power off" — silently breaking the
  documented "hardware escape even if firmware is wedged" guarantee.
  Also removed `Axp2101::SetButtonPowerOffRestarts()`, an unused and
  misleadingly-named wrapper (it actually toggled an unrelated PWROK
  pin-pull-low feature on register 0x10, not this one) that had led a
  previous investigation to the wrong fix.

## [0.6.1] - 2026-09-18

### Fixed

- Selecting a row in Todos or Notes no longer reboots the device. The
  `input_callbacks` dispatcher task ran every page callback on a 4096-byte
  stack, but page entry reads the recording archive off the SD card, and that
  FATFS/SDMMC call chain peaked at 4088 bytes — leaving no margin, so an
  interrupt arriving at depth overwrote the stack canary. FreeRTOS only checks
  that canary at a context switch, which is why the panic appeared on the next
  button press and looked like Select was at fault. The dispatcher stack is now
  8192 bytes, matching the other real-work tasks in the project.

### Added

- The boot log now reports `esp_reset_reason()`, so an unexpected reset is
  distinguishable from a deliberate restart without attaching a serial monitor
  at the right moment.

### Changed

- The boot splash now leads with the new **Chroninkle** name and mark, in a
  stacked lockup (`assets/logos/chroninkle-logo-stacked.png`,
  `EmbeddedLogoId::kChroninkleLogoStacked`), reflecting the project's rename
  from Followup. A horizontal lockup (`chroninkle-logo.png`) and an
  icon-only mark (`chroninkle-icon.png`) are generated alongside it for
  future use. The previous Folloup logo and the ALXV Labs logo it launched
  under move to a smaller "Based on" attribution line at the bottom of the
  same splash (75% of their old splash size) rather than disappearing
  (`display_service::DrawSplashScreen`). No other Followup branding changes
  yet — this is the first step of the rename.
- The Record button's quick tap is now a dedicated **Back** button instead of
  a second select/confirm button: it exits an entered list/scroll/control
  (`button_service::IsBackGesture`). The rocker-middle FN button is now the
  sole select/confirm control (`button_service::IsSelectButton`). Holding the
  rocker's down-tilt no longer exits an entered control either — that hold is
  freed up for continuous scrolling within one, reserved for later. Recording
  (press-and-hold the Record button) is unaffected. Updated the onboarding
  carousel's text and artwork (`assets/images/slide2.png`,
  `assets/images/slide3.png`) to match.

## [0.4.0] - 2026-09-13

### Added

- On-device `.txt` reader: a new "Books" item on the Home menu browses `.txt`
  files in a configurable SD card folder (`CONFIG_FOLLOWUP_TEXT_READER_FOLDER`,
  default `books`) and opens a paginated reading view. Each book remembers its
  last-read page position in a `<filename>.pos` sidecar next to it on the SD
  card. Page turns (UP/DOWN tilt) use a partial refresh; long-press DOWN
  returns to the book list.

## [0.3.1] - 2026-09-13

### Fixed

- Holding PWR to power the device back on after a manual shutdown sometimes
  didn't register on the first attempt. Shortened the AXP2101's PWRON
  power-on hold requirement from 1s to 512ms
  (`Axp2101::PowerKeyPressOnTime::k512Ms`), reducing how much uninterrupted
  contact a single press needs against physical key bounce. Confirmed
  reliable on-device across repeated shutdown/power-on cycles.

## [0.3.0] - 2026-09-11

### Changed

- Reordered the Home screen's main menu to Follow up, Todos, Notes, Topics
  (was Follow up, Topics, Notes, Todos).

## [0.2.0] - 2026-09-11

### Added

- Semantic versioning for the firmware: `version.txt` as the source of truth,
  a boot-time version log line, this changelog, and `docs/versioning.md`
  describing the workflow.

### Changed

- Baselined the starting version at 0.2.0 rather than 0.1.0, reflecting the
  substantial feature work already merged since this repo forked from
  `alxv2016/folloup-sticky` (topics, summarization, offline-transcription
  retry, settings redesign, and more — see `git log` for the full history).
