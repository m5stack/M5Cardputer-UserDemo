/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <algorithm>
#include <cstdint>

namespace lora {

enum class Region { Unset, Japan, Other868 };

struct Config {
    Region region;
    uint32_t frequencyKhz;
    uint16_t bandwidthKhz;
    uint8_t sf;
    uint8_t cr;
    uint8_t syncWord;
    int8_t powerDbm;
    uint16_t preamble;
};

constexpr uint8_t JP_CHANNELS = 8;

// U214 / 211-251216. Power is the SX1262 setting from the Cap test firmware.
// The measured antenna-port power at BW125 is a separate quantity (5 mW rated).
constexpr Config configFor(Region region, unsigned channel = 0)
{
    if (region == Region::Japan && channel < JP_CHANNELS) {
        return {region, 922000u + channel * 200u, 125, 7, 5, 0x12, 9, 8};
    }
    if (region == Region::Other868 && channel == 0) {
        return {region, 868000, 500, 7, 5, 0x34, 10, 10};
    }
    return {};
}

enum class TxResult { Started, NotReady, Busy, TooLong, Wait, Budget, RadioError };

// Keep the budget in the HAL across channel changes and app restarts. Start empty
// on boot so power cycling cannot refill it. Even a full bucket, one packet
// crossing the window boundary and 1 h of refill fit below the hourly limit.
class JapanTxBudget {
public:
    static constexpr uint32_t MAX_PACKET_US = 400000;
    static constexpr uint32_t PAUSE_US      = 50000;
    static constexpr uint32_t RAMP_GUARD_US = 1000;

    TxResult check(int64_t nowUs, uint32_t airtimeUs)
    {
        if (airtimeUs == 0 || airtimeUs >= MAX_PACKET_US - RAMP_GUARD_US) {
            return TxResult::TooLong;
        }
        if (nowUs - _lastEndUs < PAUSE_US) {
            return TxResult::Wait;
        }
        refill(nowUs);
        return _creditUs >= airtimeUs + RAMP_GUARD_US ? TxResult::Started : TxResult::Budget;
    }

    void finish(int64_t endUs, uint32_t airtimeUs, bool confirmed)
    {
        // Without TX_DONE assume the full hardware timeout. Carry any deficit
        // forward so repeated failures cannot bypass the airtime limit.
        _creditUs -= confirmed ? airtimeUs + RAMP_GUARD_US : MAX_PACKET_US;
        _lastEndUs = endUs;
    }

private:
    static constexpr int64_t CAPACITY_US      = 2000000;
    static constexpr int64_t REFILL_US_PER_MS = 99;
    static_assert(CAPACITY_US + MAX_PACKET_US + 3600000 * REFILL_US_PER_MS <= 360000000);

    int64_t _creditUs  = 0;
    int64_t _updatedUs = 0;
    int64_t _lastEndUs = 0;

    void refill(int64_t nowUs)
    {
        const auto ms = (nowUs - _updatedUs) / 1000;
        _creditUs     = std::min(CAPACITY_US, _creditUs + ms * REFILL_US_PER_MS);
        _updatedUs += ms * 1000;
    }
};

constexpr int64_t JP_LISTEN_US         = 5000;
constexpr int64_t JP_MAX_SAMPLE_GAP_US = 1000;
constexpr float JP_BUSY_DBM            = -80.0f;

// Sample instantaneous RSSI, including non-LoRa energy. Never use last-packet RSSI.
template <typename Clock, typename ReadRssi>
bool channelClear(Clock nowUs, ReadRssi readRssi)
{
    if (!(readRssi() < JP_BUSY_DBM)) {
        return false;
    }
    const auto start = nowUs();
    auto previous    = start;
    do {
        if (!(readRssi() < JP_BUSY_DBM)) {
            return false;
        }
        // A stalled SPI transaction or preempted task cannot count as listening.
        const auto sample = nowUs();
        if (sample - previous > JP_MAX_SAMPLE_GAP_US) {
            return false;
        }
        previous = sample;
    } while (previous - start < JP_LISTEN_US);
    return true;
}

}  // namespace lora
