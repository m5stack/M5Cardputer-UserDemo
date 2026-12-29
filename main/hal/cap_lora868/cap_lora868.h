/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "TinyGPSPlus/TinyGPS++.h"
#include "lora_policy.h"
#include <mooncake_log_signal.h>
#include <memory>
#include <string>

class CapLoRa868 {
public:
    CapLoRa868();
    ~CapLoRa868();

    enum class InitResult { Ready, InvalidRegion, RequiresU214, RadioError };
    InitResult initLoRa(lora::Region region, unsigned channel);
    void closeLoRa();
    void update();
    const lora::Config& config() const
    {
        return _config;
    }
    const std::string& japanStationId() const
    {
        return _stationId;
    }

    lora::TxResult loraSendMsg(const std::string& msg);
    mclog::Signal<const std::string&> onLoraMsg;
    mclog::Signal<bool> onLoraTx;

    bool initGPS();
    TinyGPSPlus* borrowGPS();
    void returnGPS();

private:
    struct Radio;
    std::unique_ptr<Radio> _radio;
    lora::Config _config{};
    lora::JapanTxBudget _jpBudget;
    int64_t _txStartedUs  = 0;
    uint32_t _txAirtimeUs = 0;
    std::string _stationId;

    void finish_tx(bool sent);
};
