#include "todo_schedule.h"

#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

namespace todo_schedule {
namespace {

bool IsLeapYear(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int DaysInMonth(int year, int month)
{
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && IsLeapYear(year)) {
        return 29;
    }
    return kDays[(month - 1) % 12];
}

// Days since 1970-01-01 (civil-from-days algorithm, proleptic Gregorian).
long DaysFromCivil(int y, int m, int d)
{
    y -= m <= 2 ? 1 : 0;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const long yoe = y - era * 400;
    const long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

Date CivilFromDays(long z)
{
    z += 719468;
    const long era = (z >= 0 ? z : z - 146096) / 146097;
    const long doe = z - era * 146097;
    const long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const long y = yoe + era * 400;
    const long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const long mp = (5 * doy + 2) / 153;
    const long d = doy - (153 * mp + 2) / 5 + 1;
    const long m = mp + (mp < 10 ? 3 : -9);
    Date out = {};
    out.year = static_cast<int>(y + (m <= 2 ? 1 : 0));
    out.month = static_cast<int>(m);
    out.day = static_cast<int>(d);
    return out;
}

// Lower-cases ASCII and keeps UTF-8 bytes as-is; everything that is not a letter, digit, ':'
// or a UTF-8 byte becomes a space so the text splits into simple words.
std::vector<std::string> Words(const std::string& text)
{
    std::vector<std::string> words;
    std::string current;
    for (char raw : text) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if (c >= 0x80 || std::isalnum(c) || c == ':' || c == '.') {
            current.push_back(static_cast<char>(c < 0x80 ? std::tolower(c) : c));
        } else if (!current.empty()) {
            words.push_back(current);
            current.clear();
        }
    }
    if (!current.empty()) {
        words.push_back(current);
    }
    // Trailing dots ("9 a.m.", "Uhr.") are noise except inside "a.m."/"p.m.".
    for (std::string& word : words) {
        while (!word.empty() && word.back() == '.' && word != "a.m." && word != "p.m.") {
            word.pop_back();
        }
    }
    return words;
}

bool EndsWith(const std::string& s, const char* suffix)
{
    const std::string tail(suffix);
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

bool Contains(const std::string& haystack, const char* needle)
{
    return haystack.find(needle) != std::string::npos;
}

int SmallNumber(const std::string& word)
{
    static const char* kEnglish[] = {"zero", "one", "two",   "three", "four", "five",
                                     "six",  "seven", "eight", "nine", "ten"};
    static const char* kGerman[] = {"null", "ein",  "zwei", "drei", "vier", "fünf",
                                    "sechs", "sieben", "acht", "neun", "zehn"};
    for (int i = 0; i <= 10; ++i) {
        if (word == kEnglish[i] || word == kGerman[i]) {
            return i;
        }
    }
    if (word == "einem" || word == "eine" || word == "einen" || word == "a") {
        return 1;
    }
    if (word.empty() || word.size() > 3) {
        return -1;
    }
    for (char c : word) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            return -1;
        }
    }
    return std::stoi(word);
}

int WeekdayIndex(const std::string& word)
{
    static const char* kEnglish[] = {"monday", "tuesday", "wednesday", "thursday",
                                     "friday", "saturday", "sunday"};
    static const char* kGerman[] = {"montag",  "dienstag", "mittwoch", "donnerstag",
                                    "freitag", "samstag",  "sonntag"};
    for (int i = 0; i < 7; ++i) {
        if (word == kEnglish[i] || word == kGerman[i]) {
            return i;
        }
    }
    if (word == "sonnabend") {
        return 5;
    }
    return -1;
}

// "14:30" -> (14, 30); "9" -> (9, 0). Returns false when the word is not a clock value.
bool ParseClock(const std::string& word, int* hour, int* minute)
{
    size_t colon = word.find(':');
    if (colon == std::string::npos) {
        colon = word.find('.');
    }
    std::string h = colon == std::string::npos ? word : word.substr(0, colon);
    std::string m = colon == std::string::npos ? "" : word.substr(colon + 1);
    // "2pm" / "9am" glued suffix handled by the caller.
    if (h.empty() || h.size() > 2) {
        return false;
    }
    for (char c : h) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            return false;
        }
    }
    if (!m.empty()) {
        if (m.size() != 2 || !std::isdigit(static_cast<unsigned char>(m[0])) ||
            !std::isdigit(static_cast<unsigned char>(m[1]))) {
            return false;
        }
    }
    *hour = std::stoi(h);
    *minute = m.empty() ? 0 : std::stoi(m);
    return *hour <= 24 && *minute < 60;
}

bool IsAm(const std::string& w)
{
    return w == "am" || w == "a.m.";
}

bool IsPm(const std::string& w)
{
    return w == "pm" || w == "p.m.";
}

int ApplyMeridiem(int hour, bool am, bool pm)
{
    if (pm && hour < 12) {
        return hour + 12;
    }
    if (am && hour == 12) {
        return 0;
    }
    return hour;
}

// Finds an alarm time; returns minutes after midnight or -1.
int FindTime(const std::vector<std::string>& words)
{
    for (size_t i = 0; i < words.size(); ++i) {
        std::string word = words[i];
        bool am = false;
        bool pm = false;
        // Glued suffixes: "2pm", "9am", "14uhr".
        if (word.size() > 2 && (EndsWith(word, "pm") || EndsWith(word, "am"))) {
            pm = EndsWith(word, "pm");
            am = !pm;
            word = word.substr(0, word.size() - 2);
        }
        bool uhr = false;
        if (word.size() > 3 && EndsWith(word, "uhr")) {
            uhr = true;
            word = word.substr(0, word.size() - 3);
        }
        int hour = 0;
        int minute = 0;
        if (!ParseClock(word, &hour, &minute)) {
            continue;
        }
        const std::string next = i + 1 < words.size() ? words[i + 1] : "";
        const std::string prev = i > 0 ? words[i - 1] : "";
        am = am || IsAm(next);
        pm = pm || IsPm(next);
        uhr = uhr || next == "uhr";
        const bool has_colon = word.find(':') != std::string::npos ||
                               (word.find('.') != std::string::npos);
        const bool cue = prev == "at" || prev == "um" || prev == "by" || prev == "bis" ||
                         prev == "gegen" || prev == "around";
        if (!(am || pm || uhr || has_colon || cue)) {
            continue;  // a bare number ("buy 2 apples") is not a time
        }
        hour = ApplyMeridiem(hour, am, pm);
        // "at 7" without am/pm: assume daytime (7 -> 7:00, but 1..6 -> afternoon).
        if (!am && !pm && !uhr && !has_colon && hour >= 1 && hour <= 6) {
            hour += 12;
        }
        if (hour == 24) {
            hour = 0;
        }
        return hour * 60 + minute;
    }
    for (const std::string& word : words) {
        if (word == "noon" || word == "mittag" || word == "mittags") {
            return 12 * 60;
        }
    }
    return -1;
}

}  // namespace

std::string FormatIsoDate(const Date& date)
{
    if (!date.valid()) {
        return {};
    }
    char buffer[16] = {};
    std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d", date.year, date.month, date.day);
    return buffer;
}

bool ParseIsoDate(const std::string& text, Date* out)
{
    if (out == nullptr || text.size() < 10) {
        return false;
    }
    int y = 0;
    int m = 0;
    int d = 0;
    if (std::sscanf(text.c_str(), "%4d-%2d-%2d", &y, &m, &d) != 3) {
        return false;
    }
    Date date = {y, m, d};
    if (!date.valid() || d > DaysInMonth(y, m)) {
        return false;
    }
    *out = date;
    return true;
}

Date AddDays(const Date& date, int days)
{
    return CivilFromDays(DaysFromCivil(date.year, date.month, date.day) + days);
}

int DaysBetween(const Date& from, const Date& to)
{
    return static_cast<int>(DaysFromCivil(to.year, to.month, to.day) -
                            DaysFromCivil(from.year, from.month, from.day));
}

int Weekday(const Date& date)
{
    // 1970-01-01 was a Thursday (index 3).
    const long days = DaysFromCivil(date.year, date.month, date.day);
    long index = (days + 3) % 7;
    if (index < 0) {
        index += 7;
    }
    return static_cast<int>(index);
}

Schedule Parse(const std::string& text, const Date& reference)
{
    Schedule schedule = {};
    if (!reference.valid()) {
        return schedule;
    }
    const std::vector<std::string> words = Words(text);
    std::string joined = " ";
    for (const std::string& word : words) {
        joined += word;
        joined += ' ';
    }

    int offset = -1;
    if (Contains(joined, "day after tomorrow") || Contains(joined, "bermorgen ")) {
        offset = 2;
    } else if (Contains(joined, " today ") || Contains(joined, " tonight ") ||
               Contains(joined, " heute ") || Contains(joined, " this morning ") ||
               Contains(joined, " this evening ")) {
        offset = 0;
    } else if (Contains(joined, " tomorrow ") || Contains(joined, " morgen ") ||
               Contains(joined, " morgen,")) {
        offset = 1;
    } else if (Contains(joined, " next week ") || Contains(joined, " nächste woche ") ||
               Contains(joined, " nächster woche ")) {
        offset = 7;
    }

    if (offset < 0) {
        for (size_t i = 0; i + 2 < words.size(); ++i) {
            if (words[i] != "in") {
                continue;
            }
            const int n = SmallNumber(words[i + 1]);
            const std::string& unit = words[i + 2];
            if (n < 0) {
                continue;
            }
            if (unit == "day" || unit == "days" || unit == "tag" || unit == "tagen") {
                offset = n;
                break;
            }
            if (unit == "week" || unit == "weeks" || unit == "woche" || unit == "wochen") {
                offset = n * 7;
                break;
            }
        }
    }

    if (offset < 0) {
        for (const std::string& word : words) {
            const int target = WeekdayIndex(word);
            if (target < 0) {
                continue;
            }
            int delta = (target - Weekday(reference) + 7) % 7;
            if (delta == 0) {
                delta = 7;  // "on Monday" said on a Monday means next Monday
            }
            offset = delta;
            break;
        }
    }

    schedule.alarm_minutes = FindTime(words);
    if (offset < 0 && schedule.alarm_minutes >= 0) {
        offset = 0;
    }
    if (offset >= 0) {
        schedule.has_day = true;
        schedule.day = AddDays(reference, offset);
    }
    schedule.alarm_loud = !(Contains(joined, " quiet ") || Contains(joined, " quietly ") ||
                            Contains(joined, " silent ") || Contains(joined, " leise ") ||
                            Contains(joined, " stumm "));
    return schedule;
}

std::string FormatTime(int minutes, bool use_24_hour)
{
    if (minutes < 0) {
        return {};
    }
    const int hour = (minutes / 60) % 24;
    const int minute = minutes % 60;
    char buffer[16] = {};
    if (use_24_hour) {
        std::snprintf(buffer, sizeof(buffer), "%02d:%02d", hour, minute);
    } else {
        const int h12 = hour % 12 == 0 ? 12 : hour % 12;
        std::snprintf(buffer, sizeof(buffer), "%d:%02d %s", h12, minute, hour < 12 ? "AM" : "PM");
    }
    return buffer;
}

}  // namespace todo_schedule
