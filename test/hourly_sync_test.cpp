#include "../hourly_sync.h"

#include <assert.h>
#include <stdio.h>

using hourly_sync::Action;
using hourly_sync::Schedule;

static time_t timestamp(int day, int hour, int minute, int second) {
    return time_t((((day * 24LL + hour) * 60 + minute) * 60) + second);
}

static struct tm localTime(int hour, int minute, int second) {
    struct tm result = {};
    result.tm_hour = hour;
    result.tm_min = minute;
    result.tm_sec = second;
    return result;
}

static Action tick(Schedule& schedule, int day, int hour, int minute,
                   int second, bool connected) {
    return schedule.update(timestamp(day, hour, minute, second),
                           localTime(hour, minute, second), connected);
}

int main() {
    Schedule normal(50);
    assert(tick(normal, 0, 12, 49, 29, false) == Action::Wait);
    assert(tick(normal, 0, 12, 49, 30, false) == Action::Connect);
    assert(tick(normal, 0, 12, 49, 40, true) == Action::Wait);
    assert(tick(normal, 0, 12, 50, 0, true) == Action::Synchronize);
    assert(tick(normal, 0, 12, 49, 59, false) == Action::Wait);
    assert(tick(normal, 0, 12, 50, 0, false) == Action::Wait);
    assert(tick(normal, 0, 13, 49, 30, false) == Action::Connect);
    assert(tick(normal, 0, 13, 50, 0, true) == Action::Synchronize);

    Schedule late(50);
    assert(tick(late, 0, 12, 49, 30, false) == Action::Connect);
    assert(tick(late, 0, 12, 50, 0, false) == Action::Connect);
    assert(tick(late, 0, 12, 50, 14, true) == Action::Synchronize);

    Schedule failure(50);
    assert(tick(failure, 0, 12, 49, 30, false) == Action::Connect);
    assert(tick(failure, 0, 12, 50, 14, false) == Action::Connect);
    assert(tick(failure, 0, 12, 50, 15, false) == Action::ConnectionFailed);
    assert(tick(failure, 0, 12, 50, 16, false) == Action::Wait);
    assert(tick(failure, 0, 13, 49, 30, false) == Action::Connect);

    Schedule midnight(0);
    assert(tick(midnight, 0, 23, 59, 29, false) == Action::Wait);
    assert(tick(midnight, 0, 23, 59, 30, false) == Action::Connect);
    assert(tick(midnight, 1, 0, 0, 0, true) == Action::Synchronize);
    assert(tick(midnight, 1, 0, 59, 30, false) == Action::Connect);
    assert(tick(midnight, 1, 1, 0, 0, true) == Action::Synchronize);

    Schedule initial(50);
    initial.recordInitialSync(timestamp(0, 12, 50, 0), localTime(12, 50, 0));
    assert(tick(initial, 0, 12, 50, 0, false) == Action::Wait);
    assert(tick(initial, 0, 13, 49, 30, false) == Action::Connect);

    Schedule imminent(50);
    imminent.recordInitialSync(timestamp(0, 12, 49, 45),
                               localTime(12, 49, 45));
    assert(tick(imminent, 0, 12, 49, 45, false) == Action::Connect);
    assert(tick(imminent, 0, 12, 50, 0, true) == Action::Synchronize);

    Schedule canceled(50);
    assert(tick(canceled, 0, 12, 49, 30, false) == Action::Connect);
    canceled.cancel();
    assert(tick(canceled, 0, 12, 49, 31, false) == Action::Connect);

    Schedule hourly(50);
    bool connected = false;
    int connectedSeconds = 0;
    int syncCount = 0;
    for (int seconds = 0; seconds < 3600; ++seconds) {
        const Action action = tick(hourly, 0, 12, seconds / 60,
                                   seconds % 60, connected);
        if (action == Action::Connect) {
            connected = true;
        } else if (action == Action::Synchronize) {
            connected = false;
            ++syncCount;
        }
        if (connected) {
            ++connectedSeconds;
        }
    }
    assert(syncCount == 1);
    assert(connectedSeconds == 30);

    puts("Hourly synchronization tests passed");
    return 0;
}
