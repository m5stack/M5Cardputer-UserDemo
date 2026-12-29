/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "app_chat/view/chat_view.h"

class LoraChatView : public ChatView {
public:
    static void showRegionMenu(lora::Region region, uint8_t channel, const char* error = nullptr);
    void open();
    void update() override;
    bool isGpsMode() const
    {
        return _is_gps_mode;
    }
    const std::string& gpsId() const
    {
        return _gps_id;
    }
    void showTxResult(lora::TxResult result);
    void finishTx(bool sent);
    void waitingForFix();

private:
    static constexpr int CONFIG_HEIGHT = 14;
    static constexpr int CHAT_TOP      = CONFIG_HEIGHT + INPUT_PANEL_HEIGHT + 12;

    bool _is_gps_mode = false;
    bool _sending     = false;
    std::string _gps_id;
    const char* _status = nullptr;

    void render_chat_interface() override;
    void render_input_panel() override;
    void send_message() override;
};
