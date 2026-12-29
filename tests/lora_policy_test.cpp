/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "hal/cap_lora868/lora_policy.h"
#include <cassert>
#include <deque>
#include <limits>

using namespace lora;

static void profiles()
{
    assert(configFor(Region::Unset).region == Region::Unset);
    assert(configFor(static_cast<Region>(255)).region == Region::Unset);
    assert(configFor(Region::Japan, 8).region == Region::Unset);
    assert(configFor(Region::Other868, 1).region == Region::Unset);
    for (unsigned ch = 0; ch < 8; ++ch) {
        const auto jp = configFor(Region::Japan, ch);
        assert(jp.region == Region::Japan && jp.frequencyKhz == 922000 + 200 * ch);
        assert(jp.bandwidthKhz == 125 && jp.powerDbm == 9 && jp.sf == 7 && jp.cr == 5);
        assert(jp.syncWord == 0x12 && jp.preamble == 8);
    }
    const auto old = configFor(Region::Other868);
    assert(old.region == Region::Other868 && old.frequencyKhz == 868000);
    assert(old.bandwidthKhz == 500 && old.powerDbm == 10 && old.sf == 7 && old.cr == 5);
    assert(old.syncWord == 0x34 && old.preamble == 10);
}

static void carrierSense()
{
    int64_t us = 0;
    auto clock = [&] { return us; };
    auto quiet = [&] {
        us += 250;
        return -80.5f;
    };
    assert(channelClear(clock, quiet));
    assert(us >= 5250);  // At least 5 ms between first and last completed reads.
    assert(!channelClear(clock, [] { return -80.0f; }));
    assert(!channelClear(clock, [] { return std::numeric_limits<float>::quiet_NaN(); }));
    us = 0;
    assert(!channelClear(clock, [&] {
        us += 250;
        return us == 5250 ? -79.5f : -100.0f;
    }));
    assert(!channelClear(clock, [&] {
        us += 5500;
        return -110.0f;
    }));
}

static void packetTiming()
{
    JapanTxBudget budget;
    assert(budget.check(100000, 50000) == TxResult::Budget);  // Empty on boot.
    constexpr int64_t now = 30000000;
    assert(budget.check(now, 0) == TxResult::TooLong);
    assert(budget.check(now, 400000) == TxResult::TooLong);
    assert(budget.check(now, 399616) == TxResult::TooLong);  // 254 bytes plus ramp allowance.
    assert(budget.check(now, 394496) == TxResult::Started);  // 253 bytes, including station ID.
    constexpr auto end = now + 394496;
    budget.finish(end, 394496, true);
    assert(budget.check(end + 49999, 50000) == TxResult::Wait);
    assert(budget.check(end + 50000, 50000) == TxResult::Started);

    JapanTxBudget interrupted;
    assert(interrupted.check(600000, 50000) == TxResult::Started);
    interrupted.finish(650000, 50000, false);
    assert(interrupted.check(1200000, 50000) == TxResult::Budget);
    assert(interrupted.check(5000000, 50000) == TxResult::Started);
}

static void rollingHour()
{
    // A saturated transmitter, starting full. Charge whole packets overlapping
    // the left edge as well as the radio ramp for each attempted transmission.
    struct Packet {
        int64_t end;
        uint32_t duration;
    };
    std::deque<Packet> recent;
    JapanTxBudget budget;
    constexpr int64_t hour = 3600LL * 1000000;
    int64_t sum = 0, peak = 0;
    unsigned blocked = 0;
    for (int64_t now = 30000000; now < 3 * hour; now += 50000) {
        const uint32_t air = 41216 + 5120 * ((now / 1000) % 70);
        auto result        = budget.check(now, air);
        if (result == TxResult::Budget) {
            ++blocked;
            continue;
        }
        assert(result == TxResult::Started);
        now += air + JapanTxBudget::RAMP_GUARD_US;
        budget.finish(now, air, true);
        while (!recent.empty() && recent.front().end <= now - hour) {
            sum -= recent.front().duration;
            recent.pop_front();
        }
        recent.push_back({now, air + JapanTxBudget::RAMP_GUARD_US});
        sum += recent.back().duration;
        peak = std::max(peak, sum);
        assert(sum <= 360000000);
    }
    assert(blocked > 0 && peak > 350000000);
}

int main()
{
    profiles();
    carrierSense();
    packetTiming();
    rollingHour();
}
