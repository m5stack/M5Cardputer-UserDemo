/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "cap_lora868.h"
#include "../hal_config.h"
#include "uart/uart_helper.h"
#include "radio_lib/EspHal.h"
#include <M5Unified.h>
#include <driver/sdspi_host.h>
#include <esp_random.h>
#include <esp_rom_sys.h>
#include <mooncake_log.h>
#include <mutex>

using lora::Region;
using lora::TxResult;

static const std::string _tag = "Cap-LoRa";

namespace {
// The original U201 has no expander. U214 also needs PI4IOE5V6408 P0 high
// for its antenna switch, independently of the SX1262 DIO2 switch.
constexpr uint8_t IO_ADDR      = 0x43;
constexpr uint8_t IO_ID        = 0x01;
constexpr uint8_t IO_DIRECTION = 0x03;
constexpr uint8_t IO_OUTPUT    = 0x05;
constexpr uint8_t IO_HIGH_Z    = 0x07;
constexpr uint8_t ANT_SW       = 0x01;
constexpr uint32_t IO_HZ       = 400000;

// RadioLib 7.2.1 normally launches TX with the SX1262 timeout disabled.
// Keep its packet setup, but also cap TX in hardware if the host stops polling.
class CapRadio : public SX1262 {
public:
    using SX1262::SX1262;
    int64_t listenDeadlineUs = 0;

    int16_t launchMode() override
    {
        if (stagedMode != RADIOLIB_RADIO_MODE_TX) {
            return SX1262::launchMode();
        }
        stagedMode = RADIOLIB_RADIO_MODE_NONE;
        // A long delay while RadioLib prepared the FIFO invalidates a clear reading.
        if (listenDeadlineUs && esp_timer_get_time() >= listenDeadlineUs) {
            return RADIOLIB_ERR_TX_TIMEOUT;
        }
        getMod()->setRfSwitchState(txMode);
        // TX and RX timers both count 15.625 us ticks.
        constexpr auto timeout = lora::JapanTxBudget::MAX_PACKET_US - lora::JapanTxBudget::RAMP_GUARD_US;
        return setTx(calculateRxTimeout(timeout));
    }
};

bool antenna_ready()
{
    uint8_t direction, output, highZ;
    auto& bus = M5.In_I2C;
    return bus.readRegister(IO_ADDR, IO_DIRECTION, &direction, 1, IO_HZ) &&
           bus.readRegister(IO_ADDR, IO_OUTPUT, &output, 1, IO_HZ) &&
           bus.readRegister(IO_ADDR, IO_HIGH_Z, &highZ, 1, IO_HZ) && (direction & output & ~highZ & ANT_SW);
}

CapLoRa868::InitResult init_antenna(Region region)
{
    using Result = CapLoRa868::InitResult;
    auto& bus    = M5.In_I2C;
    uint8_t id;
    if (!bus.readRegister(IO_ADDR, IO_ID, &id, 1, IO_HZ)) {
        return region == Region::Japan ? Result::RequiresU214 : Result::Ready;
    }
    // Manufacturer ID is in bits 7:5. Leave all unrelated expander pins alone.
    if ((id & 0xE0) != 0xA0 || !bus.bitOn(IO_ADDR, IO_OUTPUT, ANT_SW, IO_HZ) ||
        !bus.bitOn(IO_ADDR, IO_DIRECTION, ANT_SW, IO_HZ) || !bus.bitOff(IO_ADDR, IO_HIGH_Z, ANT_SW, IO_HZ) ||
        !antenna_ready()) {
        return Result::RadioError;
    }
    return Result::Ready;
}
}  // namespace

struct CapLoRa868::Radio {
    EspHal hal{HAL_PIN_SPI_SCLK, HAL_PIN_SPI_MISO, HAL_PIN_SPI_MOSI, SDSPI_DEFAULT_HOST, true};
    Module module{&hal, HAL_PIN_LORA_NSS_GPIO, HAL_PIN_LORA_DIO1_GPIO, HAL_PIN_LORA_RST_GPIO, HAL_PIN_LORA_BUSY_GPIO};
    CapRadio chip{&module};

    ~Radio()
    {
        module.term();
    }

    bool irq() const
    {
        // DIO1 stays asserted until the matching RX/TX IRQ is cleared.
        return gpio_get_level(static_cast<gpio_num_t>(HAL_PIN_LORA_DIO1_GPIO));
    }

    TxResult listen()
    {
        if (irq()) {
            return TxResult::Busy;
        }
        if (chip.startReceive() != RADIOLIB_ERR_NONE) {
            return TxResult::RadioError;
        }
        esp_rom_delay_us(500);
        bool failed      = false;
        const bool clear = lora::channelClear(esp_timer_get_time, [&]() {
            // Same command as getRSSI(false), but also check the SPI result.
            uint8_t raw = 0;
            if (module.SPIreadStream(RADIOLIB_SX126X_CMD_GET_RSSI_INST, &raw, 1) != RADIOLIB_ERR_NONE || raw == 0 ||
                raw == 0xFF) {
                failed = true;
                return 0.0f;
            }
            return -0.5f * raw;
        });
        if (failed) {
            return TxResult::RadioError;
        }
        if (!clear || irq()) {
            return TxResult::Busy;
        }
        chip.listenDeadlineUs = esp_timer_get_time() + lora::JP_LISTEN_US;
        return TxResult::Started;
    }
};

CapLoRa868::CapLoRa868()  = default;
CapLoRa868::~CapLoRa868() = default;

CapLoRa868::InitResult CapLoRa868::initLoRa(Region region, unsigned channel)
{
    closeLoRa();
    const auto cfg = lora::configFor(region, channel);
    if (cfg.region == Region::Unset) {
        return InitResult::InvalidRegion;
    }
    const auto result = init_antenna(region);
    if (result != InitResult::Ready) {
        return result;
    }

    auto radio = std::make_unique<Radio>();
    auto& chip = radio->chip;
    auto state = chip.begin(cfg.frequencyKhz / 1000.0f, cfg.bandwidthKhz, cfg.sf, cfg.cr, cfg.syncWord, cfg.powerDbm,
                            cfg.preamble, 3.0f, false);
    if (state == RADIOLIB_ERR_NONE) state = chip.setDio2AsRfSwitch(true);
    if (state == RADIOLIB_ERR_NONE) state = chip.setCurrentLimit(140);
    if (state == RADIOLIB_ERR_NONE) state = chip.startReceive();
    if (state != RADIOLIB_ERR_NONE) {
        mclog::tagError(_tag, "LoRa setup failed ({})", state);
        return InitResult::RadioError;
    }

    // Include a station identifier on all JP frames without broadcasting the Wi-Fi MAC.
    if (region == Region::Japan && _stationId.empty()) {
        _stationId = fmt::format("{:08X}", esp_random());
    }
    _radio  = std::move(radio);
    _config = cfg;
    mclog::tagInfo(_tag, "RX {} kHz BW{} SF{} CR4/{} power {} dBm", cfg.frequencyKhz, cfg.bandwidthKhz, cfg.sf, cfg.cr,
                   cfg.powerDbm);
    return InitResult::Ready;
}

void CapLoRa868::closeLoRa()
{
    if (_radio) {
        if (_txAirtimeUs) {
            finish_tx(false);
        }
        _radio->chip.standby();
        _radio.reset();
    }
    _config = {};
}

TxResult CapLoRa868::loraSendMsg(const std::string& msg)
{
    if (!_radio || _config.region == Region::Unset) {
        return TxResult::NotReady;
    }
    if (_txAirtimeUs || _radio->irq()) {
        return TxResult::Busy;
    }

    const bool japan = _config.region == Region::Japan;
    if (msg.empty() || msg.size() > RADIOLIB_SX126X_MAX_PACKET_LENGTH) {
        return TxResult::TooLong;
    }
    const auto payload = japan ? fmt::format("[{}] {}", _stationId, msg) : msg;
    if (payload.size() > RADIOLIB_SX126X_MAX_PACKET_LENGTH) {
        return TxResult::TooLong;
    }
    auto& chip         = _radio->chip;
    const auto airtime = chip.getTimeOnAir(payload.size());
    if (!airtime) {
        return TxResult::RadioError;
    }
    if (japan) {
        if (!antenna_ready()) {
            return TxResult::NotReady;
        }
        auto check = _jpBudget.check(esp_timer_get_time(), airtime);
        if (check != TxResult::Started) {
            return check;
        }
        check = _radio->listen();
        if (check != TxResult::Started) {
            return check;
        }
    }

    _txStartedUs = esp_timer_get_time();
    _txAirtimeUs = airtime;
    auto state   = chip.standby();
    if (state == RADIOLIB_ERR_NONE) {
        state = chip.startTransmit(reinterpret_cast<const uint8_t*>(payload.data()), payload.size());
    }
    if (state != RADIOLIB_ERR_NONE) {
        finish_tx(false);
        if (chip.startReceive() != RADIOLIB_ERR_NONE) {
            closeLoRa();
        }
        return TxResult::RadioError;
    }
    return TxResult::Started;
}

void CapLoRa868::finish_tx(bool sent)
{
    const auto stopped = _radio->chip.finishTransmit() == RADIOLIB_ERR_NONE;
    if (_config.region == Region::Japan) {
        auto end = esp_timer_get_time();
        if (!sent && !stopped) {
            // Lost SPI during TX. Allow for the hardware timeout before another attempt.
            end += lora::JapanTxBudget::MAX_PACKET_US;
        }
        _jpBudget.finish(end, _txAirtimeUs, sent);
    }
    _txAirtimeUs = 0;
    if (!sent) {
        mclog::tagWarn(_tag, "LoRa TX interrupted or timed out");
    }
}

void CapLoRa868::update()
{
    if (!_radio) {
        return;
    }
    auto& chip = _radio->chip;
    if (_txAirtimeUs) {
        const bool done = _radio->irq();
        if (!done && esp_timer_get_time() - _txStartedUs < _txAirtimeUs + 50000) {
            return;
        }
        const bool sent = done && chip.getIrqFlags() == RADIOLIB_SX126X_IRQ_TX_DONE;
        finish_tx(sent);
        if (chip.startReceive() != RADIOLIB_ERR_NONE) {
            closeLoRa();
        }
        onLoraTx.emit(sent);
    } else if (_radio->irq()) {
        const auto len = chip.getPacketLength();
        std::string msg(len, '\0');
        const bool received = len && chip.readData(reinterpret_cast<uint8_t*>(msg.data()), len) == RADIOLIB_ERR_NONE;
        if (chip.startReceive() != RADIOLIB_ERR_NONE) {
            closeLoRa();
        }
        if (received) {
            onLoraMsg.emit(msg);
        }
    }
}

/* -------------------------------------------------------------------------- */
/*                                     GPS                                    */
/* -------------------------------------------------------------------------- */
// https://github.com/mikalhart/TinyGPSPlus/blob/master/examples/BasicExample

static std::unique_ptr<TinyGPSPlus> _gps;
static std::mutex _gps_mutex;

static void handle_gps_msg(const char* msg)
{
    std::lock_guard<std::mutex> lock(_gps_mutex);
    while (*msg) {
        _gps->encode(*msg++);
    }
}

bool CapLoRa868::initGPS()
{
    if (_gps) {
        return true;
    }

    _gps = std::make_unique<TinyGPSPlus>();

    if (!gps_uart_helper_init(handle_gps_msg)) {
        _gps.reset();
        return false;
    }

    return true;
}

TinyGPSPlus* CapLoRa868::borrowGPS()
{
    if (!_gps) {
        mclog::tagError(_tag, "gps not initialized");
        return nullptr;
    }
    _gps_mutex.lock();
    return _gps.get();
}

void CapLoRa868::returnGPS()
{
    _gps_mutex.unlock();
}
