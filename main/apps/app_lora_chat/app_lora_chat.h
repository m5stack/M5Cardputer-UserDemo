/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "view/lora_chat_view.h"
#include <mooncake.h>
#include <memory>

class AppLoraChat : public mooncake::AppAbility {
public:
    AppLoraChat();
    ~AppLoraChat();

    void onOpen() override;
    void onRunning() override;
    void onClose() override;

private:
    std::unique_ptr<LoraChatView> _chat_view;
    lora::Region _region  = lora::Region::Unset;
    uint8_t _channel      = 0;
    int _receive_slot     = -1;
    int _tx_slot          = -1;
    uint32_t _last_gps_ms = 0;

    void show_region_menu();
    void select_region();
    void open_chat();
    void close_chat();
    void update_gps_broadcast();
};
