#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace ntp {

constexpr size_t packetSize = 48;
constexpr uint64_t epochOffset = 2208988800ULL;
constexpr int64_t minimumUnixSeconds = 1577836800LL;

inline uint32_t read32(const uint8_t* data) {
    return (uint32_t(data[0]) << 24) | (uint32_t(data[1]) << 16)
         | (uint32_t(data[2]) << 8) | uint32_t(data[3]);
}

inline void write32(uint8_t* data, uint32_t value) {
    data[0] = uint8_t(value >> 24);
    data[1] = uint8_t(value >> 16);
    data[2] = uint8_t(value >> 8);
    data[3] = uint8_t(value);
}

inline void makeRequest(uint8_t* packet, int64_t seconds, uint32_t microseconds) {
    memset(packet, 0, packetSize);
    packet[0] = 0x23;
    write32(packet + 40, uint32_t(uint64_t(seconds) + epochOffset));
    write32(packet + 44, uint32_t((uint64_t(microseconds) << 32) / 1000000));
}

inline int64_t timestampMicros(const uint8_t* timestamp) {
    const uint32_t seconds = read32(timestamp);
    if (seconds == 0 && read32(timestamp + 4) == 0) {
        return -1;
    }
    const uint64_t ntpSeconds = seconds < epochOffset
                                    ? uint64_t(seconds) + (1ULL << 32)
                                    : seconds;
    const int64_t unixSeconds = int64_t(ntpSeconds - epochOffset);
    if (unixSeconds < minimumUnixSeconds) {
        return -1;
    }
    const uint64_t fraction = read32(timestamp + 4);
    return unixSeconds * 1000000LL + int64_t((fraction * 1000000ULL) >> 32);
}

inline bool correctedTime(const uint8_t* response, size_t length,
                          const uint8_t* request, int64_t roundTripMicros,
                          int64_t* resultMicros) {
    if (length < packetSize || (response[0] >> 6) == 3
        || ((response[0] >> 3) & 7) < 3
        || ((response[0] >> 3) & 7) > 4
        || (response[0] & 7) != 4
        || response[1] == 0 || response[1] > 15
        || memcmp(response + 24, request + 40, 8) != 0
        || roundTripMicros < 0) {
        return false;
    }

    const int64_t received = timestampMicros(response + 32);
    const int64_t transmitted = timestampMicros(response + 40);
    if (received < 0 || transmitted < received) {
        return false;
    }
    const int64_t serverProcessing = transmitted - received;
    if (serverProcessing > roundTripMicros) {
        return false;
    }

    *resultMicros = transmitted + (roundTripMicros - serverProcessing) / 2;
    return true;
}

}  // namespace ntp
