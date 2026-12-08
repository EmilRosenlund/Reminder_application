// urgency.h - time driven colour escalation, deadlines and task ranking.
#pragma once

#include "core.h"
#include "model.h"

namespace urgency {

// 0..1 urgency.
//  * strict            -> 1.0 (crimson)
//  * deadline          -> ramps over escalationHours before the deadline, 1.0 when past
//  * no deadline       -> ramps over escalationHours since creation
//  * Urgent priority   -> floor of 0.86 even while still "fresh"
double Progress(const ReminderItem& task, int64_t now);

bool IsOverdue(const ReminderItem& task, int64_t now);
bool IsCritical(const ReminderItem& task, int64_t now);

D2D1_COLOR_F Color(const ReminderItem& task, int64_t now);

// "In schedule for 18h 10m" (age) - unchanged behaviour.
std::wstring AgeText(const ReminderItem& task, int64_t now);

// "Due in 2h 10m" / "Overdue 3h" / "Due Fri 14:30" / "".
std::wstring DeadlineText(const ReminderItem& task, int64_t now);

// Colour for a deadline chip (crimson when overdue, amber when close).
D2D1_COLOR_F DeadlineColor(const ReminderItem& task, int64_t now);

std::wstring NextTriggerText(const ReminderItem& task, int64_t now);

const wchar_t* PriorityLabel(int priority);
D2D1_COLOR_F PriorityColor(int priority);

// Active (not completed) tasks sorted: strict first, then priority, then
// deadline/urgency, then soonest trigger.
std::vector<const ReminderItem*> Ranked(const AppState& state, int64_t now);

D2D1_COLOR_F IdleColor();

}  // namespace urgency
