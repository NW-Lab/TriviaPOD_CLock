#include "../ntp_compensation.h"

#include <assert.h>
#include <stdio.h>

static void timestamp(uint8_t* output, int64_t seconds, uint32_t micros) {
    uint8_t packet[ntp::packetSize];
    ntp::makeRequest(packet, seconds, micros);
    memcpy(output, packet + 40, 8);
}

int main() {
    uint8_t request[ntp::packetSize];
    uint8_t response[ntp::packetSize] = {};
    ntp::makeRequest(request, 0, 0);
    response[0] = 0x24;
    response[1] = 2;
    memcpy(response + 24, request + 40, 8);
    timestamp(response + 32, 1700000000, 250000);
    timestamp(response + 40, 1700000000, 375000);

    int64_t result = 0;
    assert(ntp::correctedTime(response, sizeof(response), request, 325000, &result));
    assert(result == 1700000000475000LL);
    assert(!ntp::correctedTime(response, 47, request, 300000, &result));
    assert(!ntp::correctedTime(response, sizeof(response), request, 50000, &result));
    assert(!ntp::correctedTime(response, sizeof(response), request, -1, &result));

    response[24] ^= 1;
    assert(!ntp::correctedTime(response, sizeof(response), request, 300000, &result));
    response[24] ^= 1;
    response[0] = 0xe4;
    assert(!ntp::correctedTime(response, sizeof(response), request, 300000, &result));
    response[0] = 0x23;
    assert(!ntp::correctedTime(response, sizeof(response), request, 300000, &result));
    response[0] = 0x14;
    assert(!ntp::correctedTime(response, sizeof(response), request, 300000, &result));
    response[0] = 0x24;
    response[1] = 0;
    assert(!ntp::correctedTime(response, sizeof(response), request, 300000, &result));
    response[1] = 16;
    assert(!ntp::correctedTime(response, sizeof(response), request, 300000, &result));
    response[1] = 2;

    timestamp(response + 40, 1700000000, 125000);
    assert(!ntp::correctedTime(response, sizeof(response), request, 300000, &result));
    memset(response + 40, 0, 8);
    assert(!ntp::correctedTime(response, sizeof(response), request, 300000, &result));
    timestamp(response + 40, 1577836799, 0);
    assert(!ntp::correctedTime(response, sizeof(response), request, 300000, &result));

    timestamp(response + 32, 2085978495, 875000);
    timestamp(response + 40, 2085978496, 125000);
    assert(ntp::correctedTime(response, sizeof(response), request, 450000, &result));
    assert(result == 2085978496225000LL);
    puts("NTP compensation tests passed");
    return 0;
}
