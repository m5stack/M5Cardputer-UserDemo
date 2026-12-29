/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "app_lora_chat.h"
#include "assets/chat_lora_big.h"
#include "assets/chat_lora_small.h"
#include <apps/utils/audio/audio.h>
#include <apps/utils/common.h>
#include <mooncake_log.h>
#include <hal.h>

using lora::Region;

AppLoraChat::AppLoraChat()
{
    setAppInfo().name     = "LoRaChat";
    setAppInfo().userData = new AppIcon_t(image_data_chat_lora_big, image_data_chat_lora_small);
}

AppLoraChat::~AppLoraChat()
{
    delete static_cast<AppIcon_t*>(getAppInfo().userData);
}

void AppLoraChat::onOpen()
{
    show_region_menu();
}

void AppLoraChat::show_region_menu()
{
    close_chat();
    _region  = Region::Unset;
    _channel = 0;
    LoraChatView::showRegionMenu(_region, _channel);
}

void AppLoraChat::onRunning()
{
    if (GetHAL().homeButton.wasClicked()) {
        audio::play_random_tone();
        close();
        return;
    }

    const auto& key = GetHAL().keyboard.getLatestKeyEvent();
    if (!_chat_view) {
        select_region();
    } else if (key.state && (key.keyCode == KEY_TAB || key.keyCode == KEY_ESC)) {
        show_region_menu();
    } else {
        _chat_view->update();
        if (_chat_view->isGpsMode()) {
            update_gps_broadcast();
        }
    }
}

void AppLoraChat::select_region()
{
    const auto& key = GetHAL().keyboard.getLatestKeyEvent();
    if (!key.state || key.isModifier) {
        return;
    }
    switch (key.keyCode) {
        case KEY_1:
        case KEY_J:
            _region = Region::Japan;
            break;
        case KEY_2:
            _region = Region::Other868;
            break;
        case KEY_UP:
        case KEY_SEMICOLON:
            _region = _region == Region::Japan ? Region::Other868 : Region::Japan;
            break;
        case KEY_DOWN:
        case KEY_DOT:
            _region = _region == Region::Other868 ? Region::Japan : Region::Other868;
            break;
        case KEY_LEFT:
        case KEY_COMMA:
            if (_region != Region::Japan) return;
            _channel = (_channel + lora::JP_CHANNELS - 1) % lora::JP_CHANNELS;
            break;
        case KEY_RIGHT:
        case KEY_SLASH:
            if (_region != Region::Japan) return;
            _channel = (_channel + 1) % lora::JP_CHANNELS;
            break;
        case KEY_ENTER:
            if (_region != Region::Unset) open_chat();
            return;
        default:
            return;
    }
    LoraChatView::showRegionMenu(_region, _channel);
}

void AppLoraChat::open_chat()
{
    auto& cap         = GetHAL().capLora868;
    const auto result = cap.initLoRa(_region, _region == Region::Japan ? _channel : 0);
    if (result != CapLoRa868::InitResult::Ready) {
        const auto error = result == CapLoRa868::InitResult::RequiresU214 ? "JP needs Cap LoRa-1262 (U214)"
                                                                          : "Check Cap. Enter to retry";
        LoraChatView::showRegionMenu(_region, _channel, error);
        return;
    }

    _last_gps_ms          = 0;
    _chat_view            = std::make_unique<LoraChatView>();
    _chat_view->onSendMsg = [this](const std::string& message) {
        _chat_view->showTxResult(GetHAL().capLora868.loraSendMsg(message));
    };
    _receive_slot = cap.onLoraMsg.connect([this](const std::string& msg) { _chat_view->addMessage(msg, false); });
    _tx_slot      = cap.onLoraTx.connect([this](bool sent) { _chat_view->finishTx(sent); });
    _chat_view->open();
}

void AppLoraChat::close_chat()
{
    auto& cap = GetHAL().capLora868;
    if (_receive_slot >= 0) {
        cap.onLoraMsg.disconnect(_receive_slot);
        _receive_slot = -1;
    }
    if (_tx_slot >= 0) {
        cap.onLoraTx.disconnect(_tx_slot);
        _tx_slot = -1;
    }
    cap.closeLoRa();
    _chat_view.reset();
    GetHAL().canvas.clearScrollRect();
    GetHAL().canvas.setTextScroll(false);
}

void AppLoraChat::onClose()
{
    close_chat();
}

void AppLoraChat::update_gps_broadcast()
{
    const auto now          = GetHAL().millis();
    const uint32_t interval = _region == Region::Japan ? 5000 : 1000;
    if (now - _last_gps_ms < interval) {
        return;
    }
    _last_gps_ms = now;

    auto& cap = GetHAL().capLora868;
    auto gps  = cap.borrowGPS();
    if (!gps) return;
    const bool fixed = gps->location.isValid() && gps->location.age() < 5000;
    const auto lat   = gps->location.lat();
    const auto lng   = gps->location.lng();
    cap.returnGPS();

    if (!fixed) {
        _chat_view->waitingForFix();
        return;
    }
    std::string msg;
    if (_region == Region::Other868) {
        // Preserve the old broadcast format. JP already adds an identifier at TX.
        msg = fmt::format("[{}]\n", _chat_view->gpsId());
    }
    msg += fmt::format("Lat: {:>10.6f} {}\nLng: {:>10.6f} {}", lat, lat > 0 ? "N" : "S", lng, lng > 0 ? "E" : "W");
    _chat_view->onSendMsg(msg);
}
