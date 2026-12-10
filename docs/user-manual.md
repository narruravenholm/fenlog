# Fenlog User Manual

![Fenlog](../assets/logos/fenlog-logo.png)

Fenlog is a pocket voice notebook. Press a button, speak your thought, tag
it, and Fenlog keeps it organized — transcribed, summarized, and sorted
into Notes, Todos, and Follow-ups — on a screen that sips power and stays
legible even when it's "asleep."

This manual describes the device as it actually behaves today. A couple of
spots in the on-device onboarding carousel describe older button gestures
that no longer apply — this manual is the accurate reference. Fenlog was
renamed from **Chroninkle** (which itself began as **Followup**); a device
running older firmware still shows the old name until it's reflashed.

## Contents

- [At a glance: the buttons](#at-a-glance-the-buttons)
- [First-time setup](#first-time-setup)
- [Recording a thought](#recording-a-thought)
- [The Home screen](#the-home-screen)
- [Notes, Todos, and Follow-up](#notes-todos-and-follow-up)
- [Viewing a recording's details](#viewing-a-recordings-details)
- [Topics](#topics)
- [Books](#books)
- [Settings](#settings)
- [Locking, sleep, and battery](#locking-sleep-and-battery)
- [Shutting down and charging](#shutting-down-and-charging)
- [Tips and things that surprise people](#tips-and-things-that-surprise-people)

## At a glance: the buttons

Fenlog has three physical controls. There is no touchscreen — everything
is driven by these.

| Control | Quick action | Press and hold |
|---|---|---|
| **Record button** | **Back** — exits whatever you're currently inside (an open list, a scroll view, a switch) | **Record** a thought (see below) |
| **Rocker** (tilt up / tilt down / press in) | Tilt up or down to move the selection; press the rocker straight in (**Select**) to select/confirm | Hold a tilt to keep moving in that direction |
| **PWR** | Short press: **lock / unlock** the screen | Hold ~1 second: open a **shut down?** confirmation |

A few things worth knowing up front:

- **The rocker is one control, not three buttons.** Tilting it up or down
  moves your selection; pressing it straight in — referred to as
  **Select** in this manual — selects/confirms.
- **The Record button does double duty.** A quick tap is **Back** — it
  backs out of whatever you're currently inside. Press and *hold* it, and
  it starts recording instead. You don't need to reach for a different
  control to back out of a list versus to record.
- **Holding PWR for a full 6 seconds forces the power off**, no matter what
  the screen is doing. This is a hardware failsafe, not something you
  should need in normal use.
- The screen is e-paper: black-and-white. Opening a new screen or picking the
  device up redraws quietly, changing only what's different. Every so often it
  **visibly flashes** once to clear faint leftovers of earlier screens; it
  prefers to do that while the device lies still or right before the screen
  goes to sleep. This is normal.

## First-time setup

When nothing is configured yet, the device starts on the **Set up Fenlog**
screen:

1. **Join the Wi-Fi `Fenlog-Setup`** on your phone. It's open, no password.
   Scan the QR code on the screen with your camera to join it in one step.
2. **Open `fenlog.local`** (or `192.168.4.1`) in the browser. Most phones
   open the setup page on their own once they've joined.
3. **Add Wi-Fi, server and time zone.** As soon as the device is on your
   Wi-Fi it leaves the setup screen.

Tap Record (a quick press) to skip setup and use the device offline for now;
it shows the setup screen again on the next start until Wi-Fi is set up.

After setup, a short introduction carousel follows on the first start. Use
the **rocker** to move through it (tilt to page, press in to confirm) and close
it on the final slide. Slide 5 shows whether a server is connected and has a
QR code to fenlog.narru.dev. You can replay the carousel any time from
On first boot, Fenlog walks you through a short introduction carousel.
Use the **rocker** to move through it (tilt to move, press in to confirm),
and close it on the final slide. You can replay this carousel any time from
**Settings → Manual**.

On the setup page you can:

- **Connect Fenlog to your WiFi** — scan for networks, pick yours, enter
  the password.
- **Add your Gemini API key** — this is what powers transcription and
  summaries. Without it, recordings still save to the SD card, they just
  won't be transcribed.
- **Set your timezone and the current time/date** — needed for accurate
  timestamps on your recordings and for the "Today" grouping on Notes/Todos.

You can come back to WiFi and time settings later from the device itself
(see [Settings](#settings) below — they're the Network and Time pages in
the Settings hub) — the setup portal is only needed the first time, or if
you want to change your Gemini key.

## Recording a thought

This is the core interaction:

1. **Press and hold the Record button.** You'll hear a start cue.
   Recording actually begins fractionally before the cue finishes, so
   your first word isn't cut off — and Fenlog even keeps a rolling
   one-second buffer while the button is held, so a beat of audio right
   before you "properly" started holding it is still caught.
2. **Speak.** Recordings are capped at **10 seconds** — Fenlog is built
   for quick captures, not long dictation. If you keep holding past 10
   seconds, it stops automatically.
3. **Release the Record button.** You'll hear a stop cue and the
   recording is saved. Recordings are never played back on the device.
4. **Where it goes** depends on the screen you recorded on:
   - **Notes, Todos or Shopping** — it is saved right there and stays
     there. A todo lands under **Unsorted**; pick **Set day** to plan it.
     Shopping items join the list unsorted. (With a Fenlog server the AI also
     moves takes that clearly belong elsewhere and reads the day and time
     from what you said.)
   - **Home** — a **Save to** popup asks: **Note**, **Todo**, **Shopping** or
     **Discard** (throws it away). Your pick is final.
   - **Any other screen** — the AI decides between Note, Todo and Shopping.
   - **On a topic list** (Settings > Topics > Notes, Todos or Shopping) —
     the take becomes a new topic in that list straight away, no popup (see
     [Topics](#topics)). While it is transcribed a "Transcribing..." row
     sits at the bottom of the list; if no name could be caught, that row
     says **Couldn't catch a name** — select it to try the same take again.
5. **Transcription.** With WiFi and a Gemini key, Fenlog transcribes the
   recording in the background (a "Transcribing recording..." message for
   a few seconds; the entry itself shows "Transcribing..." until done). Without a key, a simple word rule sorts recordings started outside a
   list ("remind me", "ich muss" → Todo; "buy", "einkaufen" → Shopping).

**Record as often as you like**, on any screen: while one take is still
being transcribed, the next one is saved and transcribed right after it
("Saved - transcribes next").

**If you're offline when you record**, the clip still saves to the SD
card — it just gets marked as pending. The moment Fenlog reconnects to
WiFi, it automatically retries every pending recording. A small badge on
the status bar shows how many are waiting.

## The Home screen

Home is Fenlog's dashboard. Near the top you'll see today's date, a
rotating welcome message, and a **Todos** progress line ("3/7 completed",
or "No todos yet"). Before your first recording a hint card ("Capture your
first note with the mic") stands in its place.
Home is Fenlog's dashboard. Near the top you'll see:

Below that is the main menu, in this order, each with a count:

- **Follow up** — anything you've flagged for later.
- **Todos** — open todos.
- **Notes** — your notes.
- **Shopping** — for now this opens the topic browser; the Shopping list
  of its own comes with the Shopping update.
- **Reading** — browse and read `.txt` files from the device's [Books
  folder](#books).

When a todo alarm is due, a black card above the footer says so ("Todo
alarm - due 14:00" and its title, or "2 alarms due - since 14:00").

The footer has **Settings**, **Refresh** and the **Mic**. **Refresh** syncs:
it retries every recording that is still waiting for a transcript and
re-reads the SD card. Offline it tells you to connect WiFi first.
Without a Fenlog server (Gemini only) there is nothing to sync: Refresh
sends every recording still without a transcript (including failed ones)
to Gemini again, one after the other with a short pause, or says "Sync
needs a Fenlog server" when none is waiting. You never have to retry by
hand: recordings stuck without a transcript are retried on their own
after 5, 15 and then every 30 minutes while WiFi is on.

Move between them by tilting the rocker and pressing it in to **Select**.

## Notes, Todos, and Follow-up

These three screens share the same layout: recordings are grouped by the
day they were made. Select a day to open it, and you'll see the individual
recordings inside — each showing a snippet of its transcript (or
"Transcribing..." with a refresh icon if it hasn't been transcribed yet), its
time, and its length. Tap the
Record button to back out of an opened day and return to the list of days.

What shows up where:

- **Notes** — everything tagged Note or Idea.
- **Todos** — everything tagged Task, grouped by the day they're planned
  for (see [Todos: days and alarms](#todos-days-and-alarms)).
- **Follow-up** — anything you've flagged as a follow-up, whatever its tag,
  shown with its actual tag labeled on the row.

Selecting an item opens an actions menu. The exact options depend on the
screen:

| Action | Notes | Todos | Follow-up |
|---|:---:|:---:|:---:|
| View details | — | — | ✓ |
| Follow up / Remove follow-up | ✓ | ✓ | — |
| Turn to task | ✓ | — | — |
| Complete / Mark not done | — | ✓ | — |
| Set day / Change day | — | ✓ | — |
| Alarm on / Alarm off *(todos with a time)* | — | ✓ | — |
| Edit topics | ✓ | ✓ | — |
| Complete / Mark incomplete | — | ✓ | — |
| Complete follow-up | — | — | ✓ |
| Restore / Delete now *(archived todos)* | — | ✓ | — |
| Delete | ✓ | ✓ | ✓ |

A couple of notes on these:

- **On Notes, selecting a note opens it**: the popup shows the whole
  text (a long note opens in a text box: Up/Down scroll it, and past its end
  the focus moves on to the actions), its tag with the day and time, and
  Follow up / Edit topics / Delete. Each note's row shows its tag (the
  first topic the AI or you gave it) instead of a "Note" label.
- The **Notes footer** has Home, **Tag** (opens the list of Notes tags)
  and **Info** ("How Notes work").
- **Turn to task** (on Notes) is how you promote a Note or Idea into a
  Todo after the fact, without re-recording it.
- **Follow up on Home opens sticky cards**, one per follow-up, over the
  Home screen: date and "1 / 4" on top, the tag, time and length, then the
  text. A text too long for its box gets a scrollbar and is selected
  first: the rocker scrolls it, past the end you move on to the buttons
  (pressing it does nothing). A short text is skipped; you start on Home.
  The buttons below are **Home**, **Delete** (deletes the whole entry, also
  from Notes / Todos), **previous** and **next**. Previous is greyed out on
  the first card, next on the last (both with a single card); greyed
  buttons can't be selected. **Back** closes the cards. With nothing
  pinned it says "All caught up".
- **Complete follow-up** (on the Follow-up screen) is one-way — it marks
  the item done and clears the follow-up flag, rather than toggling back
  and forth.
- **Delete removes the recording for good** — there's no separate
  "archive vs. delete" distinction here; that's a different feature (see
  next).

### Todos: days and alarms

Todos aren't grouped by the day you recorded them but by the day they're
**for**. Just say it while recording:

- "Call the bank **tomorrow at 2 pm**" → under Tomorrow, with an alarm at 14:00.
- "Buy milk **on Friday**" → under Friday, no alarm.
- "**Heute um 9 Uhr** ..." works in German too.
- Add "**quiet**" (or "leise") for an alarm without sound.

Todos with no day wait under **Unsorted** at the bottom; use **Set day** in
their popup to pick one. A todo that isn't done by its day moves up to
**Today** until you finish it.

When an alarm is due, the device plays the alarm sound (unless it's quiet)
and a black card appears at the top of Todos. Select it for **Done** or
**Dismiss alarm**. The **i** button in the footer shows a short "How Todos
work" summary.

### Archiving completed Todos

A completed Task stays visible (checked off) for a day, then Fenlog
automatically **archives** it: the audio recording is deleted to free up SD
card space, but the transcript text is kept. (The delay is configurable — see
[Settings](#settings).)

Press the **Archive** button in the footer (next to Home) to see archived
todos; press it again, or tap Record, to go back. Each archived todo shows
how long until it's **deleted for good** — after 14 days. Its popup offers
**Restore** (back to the timeline, without the audio) or **Delete now**.
A completed Task doesn't disappear right away — it stays visible (checked
off) in Current for a while, so you can see what you've gotten done.
After it's been completed for a configurable number of days (7 by
default — see [Settings](#settings)), Fenlog automatically **archives**
it: the audio recording is deleted to free up SD card space, but the
transcript text is kept, and the item moves to the Archived view where you
can still read it. You can also archive a completed item immediately with
**Archive now** from its actions menu, rather than waiting.

## Shopping

The Shopping list holds everything you recorded as a shopping item ("add
oat milk"). Items are grouped by category: the item's first topic, so the
AI (or you) can sort them; items without one land under OTHER.

- Open a category, then press an item to **tick it off**. Ticked items turn
  grey, move to the bottom of their category and are deleted after a day.
  Without a server (one plain list, no heading) ticked items sit below a
  light grey line.
- The footer has Home, **Tag** (edit the categories) and **Info**
  ("How Shopping works"). Without a Fenlog server the list has no
  categories and the Tag button is greyed out.

## Viewing a recording's details

"View details" opens the full transcript for a recording, scrollable if
it's long — select the scroll area and tilt the rocker to move through it
in 10% steps. Below that:

- **Edit topics** opens a checklist of the [topics](#topics) of that list
  (Notes, Todos or Shopping); it saves when you pick **Close** or use the
  back gesture — select
  one to check or uncheck it, then select **Done** to save. Multiple
  topics can be checked at once.
- **Back** returns you to wherever you came from.
- **Transcribe** appears next to Back only while the recording has no
  transcript yet. Once a transcript exists, the button is gone. There is
  no Play button: recordings are never played back on the device.

## Topics

Topics are labels — a project name, say — you can attach to any Note, Idea,
or Todo, independent of its type (see [Recording a
thought](#recording-a-thought) for creating one by voice, and [Manage
topics](#manage-topics) for renaming/deleting one). The Home screen's
**Topics** item is where you browse by them:

1. Select a topic from the list.
2. You'll see everything tagged with it — Notes, Ideas, and Todos mixed
   together — grouped by day, the same way the Notes/Todos/Follow-up
   screens group their own timelines. Each row shows which type it is
   (Note/Idea/Task) so you can tell them apart.
3. Select an entry to open its [Details](#viewing-a-recordings-details).
4. Once the topic has at least one entry, a **Summarize** button appears
   next to **Back**. Select it for a Gemini-written recap of everything
   ever tagged with this topic — unlike Notes/Todos there's no recent-only
   time window, since a topic can be revisited months apart. Press **Get
   summary** to generate one; the result appears in the scrollable area
   above (same 10%-step scrolling as the Details page). Revisiting a
   topic's summary later shows the one you already generated, without
   regenerating it — press **Refresh summary** for a new one. If Gemini
   isn't connected yet, you'll see a prompt to set it up instead.
5. **Back** returns you to the topic list — or, from a topic's summary,
   to that topic's entries.

If a topic has nothing tagged with it yet, you'll see "No entries tagged
with this topic yet" and no Summarize button.

## Books

The Home screen's **Books** item opens a simple on-device reader for plain
`.txt` files — copy them onto the SD card's `books` folder (over USB mass
storage, from Settings > Storage) and they'll show up here.

- Selecting **Books** shows the books and subfolders in that folder. Titles
  are tidied for display: `notes-from-berlin.txt` shows as "Notes From
  Berlin" (the file itself is not renamed). A subfolder shows with a `>`;
  select it to open it ("Books > Classics"), tap the Record button to go
  back up. With no books, the page explains how to copy some over USB;
  a dashed line below says books can also be uploaded over the internet
  (greyed out without a Fenlog server).
  Tilt the rocker to move between them, and select one to open a menu with:
  - **Continue reading** — opens the book at the page you last left it on.
  - **Start from the beginning** — opens the book at page one, overwriting
    your saved position.
  - **Delete** — removes the book (and your saved position for it) from the
    SD card, after a confirmation. There's no undo.
- In the reading view, tilting the rocker turns the page forward (down) or
  back (up). Each book remembers the page you last left it on, so leaving
  and reopening it picks up where you stopped.
- Tap the Record button to leave the reading view and return to the book
  list.
- You can page back all the way to the start of the book at any time,
  including right after reopening it — not just through pages turned in the
  current session. Reopening a book you've read a long way into may take a
  moment to open while it re-figures out where earlier pages started.
- The reader only reads `.txt` files — other formats aren't supported.
  Articles need a Fenlog server and are not shown without one.

## Typing text (Type on phone)

The device has no on-screen keyboard while it has a network. Whenever you
need to type something (a topic name, a password), a **Type on phone**
screen opens instead:

1. On a phone in the same Wi-Fi (or joined to the device's setup hotspot),
   open the address shown — `http://fenlog.local`, or the number address
   below it — or scan the QR code.
2. Enter the 4-digit code shown on the device, type your text, and tap
   **Send to device**. The text lands in the field and the screen closes.

Select **Cancel** to close the screen without text. The page only accepts
text while this screen is open and the code matches. Without any network,
the old on-screen keyboard is used instead.

## Settings

Settings is a hub, like a phone's settings app: a scrolling list of cards
(each row shows its current value on the right):

- **Network** — Wi-Fi, saved networks, Access Point and server.
- **Time** — timezone and clock.
- **Storage** — SD card status and management.
- **Sounds** — shows On or Off; select it to switch. With Sounds off the
  device makes no clicks, lock/unlock or popup sounds (error sounds and the
  recording start/stop cues still play). Sounds are off by default.
- **Topics** — create, rename, and delete topics.
- **Sync** — greyed out and shows "no server": sync needs a Fenlog server.
  Your recordings stay on the device.
- **Features** — a checklist of the optional parts of the app: Todos, Todo
  alarms, Shopping, Follow up, Books and Suggest new tags. Untick one and
  select **Done** to switch it off. Notes is always on. With Todos off the
  lock screen no longer lists your open todos. **Archive settings** at the
  bottom opens how long done todos stay before they are archived.
- **About** — firmware version, acknowledgments and the Changelog.
- **Manual** — replays the first-time onboarding carousel.

Select a heading to open its page. Every one of those pages has its own
**Back** button at the bottom that returns you to this Settings hub. The
footer's **Home** icon, on any of them, is different — it jumps straight
back to the Home screen, skipping the hub.

### Network

From the top:

1. **Wi-Fi** — toggle Wi-Fi on or off.
2. **Switch automatically** — when on, Fenlog reconnects on its own if the
   connection drops. Greyed out while Wi-Fi is off.
3. **Saved** — your saved network with its state (connected, connecting or
   saved). Select it to reconnect.
4. **+ Add network** — searches for nearby networks and shows them in a
   list. Pick one; open networks connect right away, otherwise type the
   password on your phone.
5. **Access point** — toggle Fenlog's own setup hotspot; the row under it
   shows its name.
6. **Server** — shows "No server". Select it to open **Network – no
   server**: which AI features work with just a Gemini key (marked with a
   check) and which need a server (greyed), your Gemini key (last four
   characters), **Change key** to type a new key on your phone, and a QR
   code to fenlog.narru.dev for setting up a server.

### Time

Set your timezone from a picker, or enter the date and time by hand in the
fields provided (hour, minute, AM/PM, month, day, year). Press **Sync &
Save** when you're done — it both saves what you entered and re-syncs the
clock.

### Storage

1. Free space and usage percent on the SD card (only shown when a card is
   inserted and mounted).
2. **Enable OTG** — mounts the SD card as a USB drive on a computer you've
   connected via USB-C, so you can pull files off directly. While this is
   active, the card is unavailable to Fenlog itself, and you'll need to
   explicitly **Disable OTG mode** to get it back (there's no accidental
   way out of this while the cable's connected — that's intentional, so
   Fenlog doesn't touch the card while your computer has it mounted).
3. **Format SD** — erases the SD card completely. Fenlog asks you to
   confirm ("Formatting the SD card will erase everything on the card") —
   there's no undo once you confirm.

### Todos

**Move done todos to Archive** — how many days a completed Todo stays in
the active list before it moves to the Archive (see [Archiving completed
Todos](#archiving-completed-todos)). Choices are 1, 3, 7, 14, 30, 60, or
90 days, or **Never** to turn off automatic archiving entirely. Default is
1 day.

**Delete from Archive** — how many days archived todos are kept before
they are deleted for good (7, 14, 30 or 90 days, or **Never**). Default is
14 days.

**AI: Auto topics + tags / Suggest new tags** — greyed out without a Fenlog
server; with only a Gemini key you give entries a topic yourself (open the
entry, then **Edit topics**).

### About

Shows the installed firmware version and the credits: Fenlog builds on
Chroninkle by mach1na and Followup by ALXV Labs, and is licensed under the
GNU GPLv3. **Changelog** opens what changed in each version; Up/Down
scrolls it and the back gesture returns to About.

### Manage topics

Create, rename, and delete [topics](#topics) — labels you can use to group
notes, ideas, and todos across a project, independent of their Note/Idea/Todo
type. Three are there from the start (**Home**, **Car**, **Shopping**) so the
list isn't empty on first boot; rename or delete them like any topic you add
yourself. You can also create a topic by voice without coming here at
all — see the **Topic** tag option in [Recording a
thought](#recording-a-thought).

Each row shows the tag and how many entries use it, or "suggested" (added
by the AI, not confirmed yet) or "pending delete".

- **Add a topic by voice** — open Notes, Todos or Shopping here, hold the
  mic and say the name; that take becomes a new topic in that list. The
  **i** button in the footer explains how topics work.
- Select a **suggested** tag: **Keep** (the AI uses it from now on) or
  **Remove**.
- Select a **used** tag: **Keep using**, **Rename** (keyboard) or
  **Pending delete** — the AI stops using it right away and it is deleted
  a day later; its entries simply lose the tag.
- Select a **pending delete** tag: **Keep using** or **Delete now**.

## Locking, sleep, and battery

**Locking**: a short press of PWR locks the screen. Locking also puts the
display straight to sleep — it doesn't wait out the usual inactivity
timer — so a locked device you drop in a pocket or bag goes dark right
away rather than staying lit for a few more minutes. The frozen screen
you'll see while locked is a quick summary of your pending Todos (see
below), not a clock.

While locked, **jostling the device does not wake it** — only a real
button press does. This is deliberate: motion alone (walking, being carried
in a bag) is ignored so a locked device doesn't keep flashing itself awake.

**Recording while locked**: hold the Record button, even while the screen
is locked and asleep, and it records right away — no unlock, no extra press
to wake it first. The take is saved as a Note straight away (no "Save to"
popup). A quick tap on the Record button only wakes the screen. Once the
take is saved and transcribed, the screen goes back to sleep on its own
right away (the leaf icon returns) instead of waiting the usual 3 minutes.

**Unlocking**: press PWR again. Unlike locking, it lands you straight back
on the Home screen in one step rather than needing a second press.

**The lock screen itself** shows, at a glance:
- The current weekday and date.
- A **"TO-DO"** heading followed by up to eight pending Todos, one line
  each (anything flagged as a follow-up is shown first). If there are more
  than eight, a "+N more pending" line follows. If you're all caught up,
  a sparkle and "All caught up" show in the middle of the screen.
- A short black mark on the right edge, next to the PWR key, as a hint
  where to press.

**Auto-sleep** (when you're not locked, but the device has just been left
alone): after about 3 minutes of no motion, the screen goes to sleep —
it freezes on whatever was last shown rather than blanking, so it still
reads as "resting," not "off" or broken. After about 15 minutes of
continued inactivity, the device goes into a deeper low-power
sleep and disconnects WiFi; press the Record button or PWR to wake it back up.

**Saving battery**: while the device is locked it does no network work —
waiting transcriptions are retried when you unlock it. Below 15 % battery
(and not on USB) it skips them too. Locking makes no sound. The device
writes one line per hour to `fenlog/battery.csv` on the SD card (time,
battery %, active/idle/locked, USB) so battery use can be checked.

## Shutting down and charging

**Shutting down**: hold PWR for about a second. A confirmation appears —
"Shut down?" — with **Cancel**
and **Shut down** options. Confirming powers the device off. If it's
plugged into USB power at the time, it'll actually stay on until you
unplug the cable — shutting down and unplugging together is what fully
powers it off on external power.

As a last resort, **holding PWR continuously for 6 seconds cuts power
immediately**, regardless of what the screen is doing — useful if the
device is ever unresponsive.

**Charging**: plug in via USB-C. The status bar shows your battery
percentage and a charging indicator while power is connected.

## Tips and things that surprise people

- **Recordings are short on purpose** — 10 seconds max. Think "quick
  capture," not dictation.
- **Discard really discards** — nothing touches the SD card until you
  pick a tag other than Discard.
- **"Task" is what "Todos" means** — if you're looking for the tag that
  puts something on your Todos list, it's called Task in the tagging
  menu.
- **Archiving isn't deleting** — an archived Todo's transcript stays
  readable in the Archived view; only its audio goes away, and only after
  it's already been marked complete for a while (or you archive it
  yourself).
- **A locked, sleeping screen isn't broken** — e-paper stays on whatever
  it last drew when it sleeps; that's expected, not a bug.
