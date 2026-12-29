/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "lora_chat_view.h"
#include <apps/utils/theme.h>
#include <mooncake_log.h>

using lora::Region;
using lora::TxResult;

void LoraChatView::showRegionMenu(Region region, uint8_t channel, const char* error)
{
    auto& canvas = GetHAL().canvas;
    canvas.setTextScroll(false);
    canvas.setBaseColor(THEME_COLOR_BG);
    canvas.fillScreen(THEME_COLOR_BG);
    canvas.setTextSize(1);
    canvas.setTextDatum(textdatum_t::top_left);
    canvas.setFont(FONT_BASIC);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString("LoRa region", 4, 1);
    canvas.setTextColor(TFT_ORANGE);
    canvas.drawString("TX OFF", 163, 6, &fonts::Font0);

    const auto row = [&](const char* label, const lora::Config& cfg, int y) {
        const bool selected = cfg.region == region;
        canvas.fillRoundRect(2, y, canvas.width() - 4, 22, 4, selected ? THEME_COLOR_SYSTEM_BAR : 0x494949u);
        canvas.setTextColor(selected ? THEME_COLOR_SYSTEM_BAR_TEXT : TFT_WHITE);
        canvas.drawString(label, 8, y + 3);
        const auto freq = fmt::format("{}.{} MHz", cfg.frequencyKhz / 1000, cfg.frequencyKhz / 100 % 10);
        canvas.drawRightString(freq.c_str(), canvas.width() - 8, y + 3);
    };
    row("1  Japan", lora::configFor(Region::Japan, channel), 21);
    row("2  Other", lora::configFor(Region::Other868), 47);

    canvas.setFont(&fonts::Font0);
    canvas.setTextColor(error ? TFT_ORANGE : TFT_CYAN);
    if (error) {
        canvas.drawString(error, 4, 76);
    } else if (region == Region::Japan) {
        canvas.drawString("U214 only    Left/Right channel", 4, 76);
    } else if (region == Region::Other868) {
        canvas.drawString("Outside JP, where 868 is allowed", 4, 76);
    } else {
        canvas.drawString("Fit antenna, then select region", 4, 76);
    }
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString("1/2 Select   Enter OK   Home Exit", 4, 94);
    GetHAL().pushCanvas();
}

void LoraChatView::open()
{
    // Poll the same per-frame key as the region menu, only after confirmation.
    render_chat_interface();
}

void LoraChatView::update()
{
    const auto& key = GetHAL().keyboard.getLatestKeyEvent();
    if (_is_gps_mode) {
        if (key.state && key.keyCode == KEY_ENTER) {
            _is_gps_mode = false;
            _status      = _sending ? "Finishing last packet..." : nullptr;
            render_chat_interface();
        }
        return;
    }
    if (!_sending && key.keyCode != KEY_NONE && key.state && !key.isModifier) {
        _status = nullptr;
        handle_key_event(key);
    }
    ChatView::update();
}

void LoraChatView::showTxResult(TxResult result)
{
    _sending = result == TxResult::Started;
    switch (result) {
        case TxResult::Started:
            _status = "Sending...";
            break;
        case TxResult::NotReady:
            _status = "Check Cap. Tab to select region";
            break;
        case TxResult::Busy:
            _status = "Channel busy. Try again";
            break;
        case TxResult::TooLong:
            _status = "Too long. Shorten message";
            break;
        case TxResult::Wait:
            _status = "TX pause. Try again";
            break;
        case TxResult::Budget:
            _status = "Airtime limit. Wait and retry";
            break;
        case TxResult::RadioError:
            _status = "Radio error. Check Cap";
            break;
    }
    render_input_panel();
}

void LoraChatView::finishTx(bool sent)
{
    _sending = false;
    if (!sent) {
        showTxResult(TxResult::RadioError);
        return;
    }
    _status = nullptr;
    // GPS frames have no draft. Enter may have stopped GPS while TX was pending.
    if (_input_buffer.empty()) {
        render_input_panel();
    } else {
        std::string sentMessage;
        sentMessage.swap(_input_buffer);
        addMessage(sentMessage, true);
    }
}

void LoraChatView::waitingForFix()
{
    _status = "Waiting for GPS fix. TX paused";
    render_input_panel();
}

void LoraChatView::render_input_panel()
{
    auto& canvas    = GetHAL().canvas;
    const auto& cfg = GetHAL().capLora868.config();
    canvas.fillRect(0, 0, canvas.width(), CHAT_TOP, THEME_COLOR_BG);
    canvas.setTextColor(TFT_CYAN);
    if (cfg.region == Region::Unset) {
        canvas.drawString("Radio offline. Tab to retry", 3, 3, &fonts::Font0);
    } else {
        auto line = fmt::format("{} {}.{}MHz BW{} SF{} 4/{} {}dBm", cfg.region == Region::Japan ? "JP" : "OTH",
                                cfg.frequencyKhz / 1000, cfg.frequencyKhz / 100 % 10, cfg.bandwidthKhz, cfg.sf, cfg.cr,
                                cfg.powerDbm);
        canvas.drawString(line.c_str(), 3, 3, &fonts::Font0);
    }

    canvas.fillRect(0, CONFIG_HEIGHT, canvas.width(), INPUT_PANEL_HEIGHT, 0x565656u);
    canvas.setTextColor(TFT_WHITE);
    if (_is_gps_mode) {
        canvas.drawString("GPS on   Enter to stop", 4, CONFIG_HEIGHT + 1);
    } else {
        const size_t visible = (canvas.width() - 8) / FONT_REPL_WIDTH - 3;
        const auto offset    = _input_buffer.size() > visible ? _input_buffer.size() - visible : 0;
        auto line = std::string(offset ? "< " : "> ") + _input_buffer.substr(offset) + (_cursor_state ? "_" : " ");
        canvas.drawString(line.c_str(), 4, CONFIG_HEIGHT + 1);
    }

    canvas.setTextColor(_status ? TFT_ORANGE : TFT_LIGHTGREY);
    const char* help = _is_gps_mode ? "Broadcasting GPS    Tab Region" : "Type gps to broadcast  Tab Region";
    canvas.drawString(_status ? _status : help, 3, CONFIG_HEIGHT + INPUT_PANEL_HEIGHT + 2, &fonts::Font0);
    GetHAL().pushCanvas();
}

void LoraChatView::render_chat_interface()
{
    auto& canvas = GetHAL().canvas;
    canvas.fillScreen(THEME_COLOR_BG);
    canvas.setBaseColor(THEME_COLOR_BG);
    canvas.setFont(FONT_REPL);
    canvas.setTextSize(1);
    canvas.setTextDatum(textdatum_t::top_left);
    canvas.setScrollRect(0, CHAT_TOP, canvas.width(), canvas.height() - CHAT_TOP);
    canvas.setTextScroll(true);
    canvas.setCursor(0, CHAT_TOP);
    canvas.setTextColor(TFT_LIGHTGREY);
    if (_is_gps_mode) {
        canvas.printf("GPS device [%s]\n", _gps_id.c_str());
    } else {
        canvas.println("Chat ready");
    }
    render_input_panel();
}

void LoraChatView::send_message()
{
    if (_input_buffer.empty()) return;
    if (_input_buffer == "gps") {
        auto& cap = GetHAL().capLora868;
        if (cap.config().region == Region::Unset) {
            showTxResult(TxResult::NotReady);
            return;
        }
        if (!cap.initGPS()) {
            _status = "GPS unavailable";
            render_input_panel();
            return;
        }
        if (cap.config().region == Region::Japan) {
            _gps_id = cap.japanStationId();
        } else {
            const auto mac = GetHAL().getDeviceMac();
            _gps_id        = fmt::format("{:02X}{:02X}{:02X}", mac[3], mac[4], mac[5]);
        }
        _input_buffer.clear();
        _is_gps_mode = true;
        _status      = "Waiting for GPS fix. TX paused";
        render_chat_interface();
    } else if (onSendMsg) {
        onSendMsg(_input_buffer);
    }
}
