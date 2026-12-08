#include "urgency.h"

#include <ctime>

namespace urgency {

namespace {

struct Stop {
    float p;
    uint32_t rgb;
};

// Matches the spec: slate blue -> amber -> orange -> crimson.
const Stop kStops[] = {
    {0.00f, 0x2B6CB0},
    {0.33f, 0xECC94B},
    {0.66f, 0xDD6B20},
    {1.00f, 0xC53030},
};

D2D1_COLOR_F FromHex(uint32_t rgb, float a = 1.0f) {
    return D2D1::ColorF(rgb, a);
}

}  // namespace

double Progress(const ReminderItem& task, int64_t now) {
    if (task.strict) return 1.0;

    double window = (double)std::max(1, task.escalationHours) * 3600.0;
    double p = 0.0;

    if (task.hasDeadline()) {
        double remaining = (double)(task.deadlineAt - now);
        if (remaining <= 0.0) {
            p = 1.0;
        } else {
            p = 1.0 - remaining / window;
        }
    } else {
        p = (double)(now - task.createdAt) / window;
    }

    if (p < 0.0) p = 0.0;
    if (p > 1.0) p = 1.0;

    // An "Urgent" priority task should never look calm.
    if (task.priority >= (int)Priority::Urgent && p < 0.86) p = 0.86;
    return p;
}

bool IsOverdue(const ReminderItem& task, int64_t now) {
    if (task.hasDeadline()) return now > task.deadlineAt;
    return Progress(task, now) >= 1.0;
}

bool IsCritical(const ReminderItem& task, int64_t now) {
    return task.strict || IsOverdue(task, now) ||
           task.priority >= (int)Priority::Urgent;
}

D2D1_COLOR_F Color(const ReminderItem& task, int64_t now) {
    if (task.strict) return FromHex(0xC53030);
    double p = Progress(task, now);
    const int n = (int)(sizeof(kStops) / sizeof(kStops[0]));
    if (p <= kStops[0].p) return FromHex(kStops[0].rgb);
    for (int i = 1; i < n; ++i) {
        if (p <= kStops[i].p) {
            float t = (float)((p - kStops[i - 1].p) / (kStops[i].p - kStops[i - 1].p));
            D2D1_COLOR_F a = FromHex(kStops[i - 1].rgb);
            D2D1_COLOR_F b = FromHex(kStops[i].rgb);
            return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                                a.b + (b.b - a.b) * t, 1.0f);
        }
    }
    return FromHex(kStops[n - 1].rgb);
}

std::wstring AgeText(const ReminderItem& task, int64_t now) {
    int64_t seconds = now - task.createdAt;
    if (seconds < 0) seconds = 0;
    return core::Format(L"In schedule for %s", core::HumanDelta(seconds).c_str());
}

std::wstring DeadlineText(const ReminderItem& task, int64_t now) {
    if (!task.hasDeadline()) return L"";
    if (now >= task.deadlineAt) {
        return core::Format(L"Overdue %s", core::HumanDelta(now - task.deadlineAt).c_str());
    }
    int64_t remaining = task.deadlineAt - now;
    if (remaining < 86400) {
        return core::Format(L"Due in %s", core::HumanDelta(remaining).c_str());
    }
    time_t t = (time_t)task.deadlineAt;
    tm local{};
    _localtime64_s(&local, &t);
    static const wchar_t* kMonths[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                       L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    static const wchar_t* kDays[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
    int mo = local.tm_mon;
    int wd = local.tm_wday;
    if (mo < 0 || mo > 11) mo = 0;
    if (wd < 0 || wd > 6) wd = 0;
    std::wstring clock = core::ClockShort(task.deadlineAt);
    return core::Format(L"Due %s %d %s %s", kDays[wd], local.tm_mday, kMonths[mo],
                        clock.c_str());
}

D2D1_COLOR_F DeadlineColor(const ReminderItem& task, int64_t now) {
    if (!task.hasDeadline()) return FromHex(0x93A1B5);
    if (now >= task.deadlineAt) return FromHex(0xFF8F8F);
    int64_t remaining = task.deadlineAt - now;
    if (remaining <= 2 * 3600) return FromHex(0xFFC46B);
    return FromHex(0xA9C0DB);
}

std::wstring NextTriggerText(const ReminderItem& task, int64_t now) {
    if (task.nextTriggerAt == 0) return L"No further reminder";
    if (task.nextTriggerAt <= now) return L"Due now";
    std::wstring today = core::DateStamp(now);
    std::wstring day = core::DateStamp(task.nextTriggerAt);
    std::wstring clock = core::ClockShort(task.nextTriggerAt);
    if (day == today) return L"Today " + clock;
    if (day == core::DateStamp(now + 86400)) return L"Tomorrow " + clock;
    time_t t = (time_t)task.nextTriggerAt;
    tm local{};
    _localtime64_s(&local, &t);
    static const wchar_t* kMonths[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                       L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    int mon = local.tm_mon;
    if (mon < 0 || mon > 11) mon = 0;
    return core::Format(L"%s %d, %s", kMonths[mon], local.tm_mday, clock.c_str());
}

const wchar_t* PriorityLabel(int priority) {
    switch ((Priority)priority) {
        case Priority::Low: return L"LOW";
        case Priority::High: return L"HIGH";
        case Priority::Urgent: return L"URGENT";
        default: return L"NORMAL";
    }
}

D2D1_COLOR_F PriorityColor(int priority) {
    switch ((Priority)priority) {
        case Priority::Low: return FromHex(0x8A94A6);
        case Priority::High: return FromHex(0xE0A33A);
        case Priority::Urgent: return FromHex(0xE5533E);
        default: return FromHex(0x4C8DF6);
    }
}

std::vector<const ReminderItem*> Ranked(const AppState& state, int64_t now) {
    std::vector<const ReminderItem*> out;
    out.reserve(state.tasks.size());
    for (const auto& t : state.tasks)
        if (!t.completed) out.push_back(&t);

    std::sort(out.begin(), out.end(), [now](const ReminderItem* a, const ReminderItem* b) {
        if (a->strict != b->strict) return a->strict;
        if (a->priority != b->priority) return a->priority > b->priority;

        // Soonest deadline first; tasks without a deadline come after.
        int64_t da = a->hasDeadline() ? a->deadlineAt : INT64_MAX;
        int64_t db = b->hasDeadline() ? b->deadlineAt : INT64_MAX;
        if (da != db) return da < db;

        double pa = Progress(*a, now);
        double pb = Progress(*b, now);
        if (std::fabs(pa - pb) > 0.0001) return pa > pb;

        int64_t ta = a->nextTriggerAt == 0 ? INT64_MAX : a->nextTriggerAt;
        int64_t tb = b->nextTriggerAt == 0 ? INT64_MAX : b->nextTriggerAt;
        if (ta != tb) return ta < tb;
        return a->createdAt < b->createdAt;
    });
    return out;
}

D2D1_COLOR_F IdleColor() {
    // Muted slate, but light enough to stay legible on dark and light wallpapers.
    return D2D1::ColorF(0x5C6577, 0.92f);
}

}  // namespace urgency
