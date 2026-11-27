#pragma once

#include "CoreMinimal.h"

namespace RiverfrontCalendar
{
constexpr int64 MinutesPerHour = 60;
constexpr int64 MinutesPerDay = 24 * MinutesPerHour;
constexpr int64 Morning = 7 * MinutesPerHour + 15;
constexpr double GameMinutesPerSecond = 2.;

inline FDateTime DateTime(int64 Minute)
{
    return FDateTime(2026, 6, 1) + FTimespan::FromMinutes(double(Minute));
}

inline int64 NextMorning(int64 Minute)
{
    const int64 Day = Minute / MinutesPerDay;
    return (Day + (Minute % MinutesPerDay >= Morning)) * MinutesPerDay + Morning;
}
}

struct FRiverfrontClockState
{
    int64 Minute = RiverfrontCalendar::Morning;
    bool bRunning = true;
};
