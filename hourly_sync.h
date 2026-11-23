#pragma once

#include <time.h>

namespace hourly_sync {

constexpr int wakeBeforeSeconds = 30;
constexpr int connectionGraceSeconds = 15;

enum class Action {
    Wait,
    Connect,
    Synchronize,
    ConnectionFailed,
};

class Schedule {
public:
    explicit Schedule(int minute) : syncMinute_(minute) {}

    void recordInitialSync(time_t now, const struct tm& localTime) {
        if (localTime.tm_min == syncMinute_) {
            lastAttempt_ = now - localTime.tm_sec;
            hasLastAttempt_ = true;
        }
    }

    Action update(time_t now, const struct tm& localTime, bool connected) {
        if (!pending_) {
            const int secondsInHour = localTime.tm_min * 60 + localTime.tm_sec;
            const int secondsUntilSync =
                (syncMinute_ * 60 - secondsInHour + 3600) % 3600;
            const time_t nextSync = now + secondsUntilSync;
            if (secondsUntilSync <= wakeBeforeSeconds
                && (!hasLastAttempt_ || nextSync != lastAttempt_)) {
                due_ = nextSync;
                pending_ = true;
            }
        }

        if (!pending_) {
            return Action::Wait;
        }

        if (now >= due_) {
            if (connected) {
                finish();
                return Action::Synchronize;
            }
            if (now - due_ >= connectionGraceSeconds) {
                finish();
                return Action::ConnectionFailed;
            }
        }
        return connected ? Action::Wait : Action::Connect;
    }

    void cancel() {
        pending_ = false;
    }

private:
    void finish() {
        lastAttempt_ = due_;
        hasLastAttempt_ = true;
        pending_ = false;
    }

    int syncMinute_;
    time_t due_ = 0;
    time_t lastAttempt_ = 0;
    bool pending_ = false;
    bool hasLastAttempt_ = false;
};

}  // namespace hourly_sync
