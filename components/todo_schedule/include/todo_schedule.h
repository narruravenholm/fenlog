#ifndef TODO_SCHEDULE_H_
#define TODO_SCHEDULE_H_

#include <string>

// Pure, dependency-free helpers for the Todos timeline: calendar-day math and a small
// English/German phrase parser that reads a planned day and an optional alarm time out of a
// todo's transcript ("tomorrow buy milk", "remind me at 2 pm", "Montag um 9 Uhr Zahnarzt").
// Everything is relative to a reference day (the day the todo was recorded), so re-parsing an
// old transcript always gives the same answer.
namespace todo_schedule {

struct Date {
    int year = 0;
    int month = 0;  // 1-12
    int day = 0;    // 1-31

    bool valid() const { return year > 0 && month >= 1 && month <= 12 && day >= 1 && day <= 31; }
    bool operator==(const Date& other) const = default;
};

struct Schedule {
    bool has_day = false;
    Date day = {};
    // Alarm time in minutes after local midnight; -1 = no time / no alarm.
    int alarm_minutes = -1;
    // "quiet"/"leise"/"silent" in the text -> quiet alarm; loud is the default.
    bool alarm_loud = true;
};

// "YYYY-MM-DD" <-> Date. FormatIsoDate returns "" for an invalid date.
std::string FormatIsoDate(const Date& date);
bool ParseIsoDate(const std::string& text, Date* out);

Date AddDays(const Date& date, int days);
// Days from `from` to `to` (negative when `to` is earlier).
int DaysBetween(const Date& from, const Date& to);
// 0 = Monday ... 6 = Sunday.
int Weekday(const Date& date);

// Reads the planned day + alarm from free text, relative to `reference` (the recording day).
// A time without a day plans the todo for the reference day. No day and no time -> has_day
// false (the todo goes to Unsorted).
Schedule Parse(const std::string& text, const Date& reference);

// "07:30" (24 h) or "7:30 AM" (12 h).
std::string FormatTime(int minutes, bool use_24_hour);

}  // namespace todo_schedule

#endif  // TODO_SCHEDULE_H_
