// model.h - persisted application state.
#pragma once

#include "core.h"

enum class SourceType { Manual, Email };

// Ordering follows importance: Low < Normal < High < Urgent.
enum class Priority { Low = 0, Normal = 1, High = 2, Urgent = 3 };

struct ReminderItem {
    std::wstring id;
    SourceType   source = SourceType::Manual;
    std::wstring title;
    std::wstring notes;        // sender for email tasks
    std::wstring emailPath;    // cached .eml/.msg copy
    bool         strict = false;       // hard deadline / must not slip
    bool         completed = false;
    int          priority = (int)Priority::Normal;
    int64_t      createdAt = 0;      // unix seconds (UTC)
    int64_t      deadlineAt = 0;     // 0 = no explicit deadline
    int64_t      nextTriggerAt = 0;  // 0 = no further automatic popup
    int          repeatMinutes = 0;  // 0 = one-shot
    int          escalationHours = 24;
    int          snoozeCount = 0;

    bool isEmail() const { return source == SourceType::Email; }
    bool hasTrigger() const { return nextTriggerAt > 0; }
    bool hasDeadline() const { return deadlineAt > 0; }
};

struct AppState {
    std::wstring lastBriefingDate;      // local "YYYY-MM-DD"
    double       edgeTabTop = 240.0;    // pixels from top of work area
    int          escalationHours = 24;
    int          winX = 0, winY = 0, winW = 0, winH = 0;  // dashboard placement
    bool         startupConfigured = false;  // first-run autostart decision made
    std::vector<ReminderItem> tasks;
};
