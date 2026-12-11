// Dummy ECU bellek haritası (gerçek projede A2L'den gelir).
#pragma once

#include "ccp/Measurement.h"

#include <cstdint>
#include <QVector>

namespace ecu {

constexpr uint8_t  AddrExt   = 0x00;
constexpr uint32_t RamBase   = 0x00010000;
constexpr uint32_t RamSize   = 0x1000;

constexpr uint32_t AddrEngineSpeed   = RamBase + 0x00;
constexpr uint32_t AddrCoolantTemp   = RamBase + 0x02;
constexpr uint32_t AddrBatteryVolt   = RamBase + 0x04;
constexpr uint32_t AddrThrottle      = RamBase + 0x06;
constexpr uint32_t AddrGear          = RamBase + 0x07;
constexpr uint32_t AddrVehicleSpeed  = RamBase + 0x08;
constexpr uint32_t AddrOilPressure   = RamBase + 0x0A;
constexpr uint32_t AddrUptime        = RamBase + 0x0C;
constexpr uint32_t AddrFaultFlags    = RamBase + 0x10;

constexpr uint32_t AddrSlaveId       = RamBase + 0x100;
inline const char *SlaveId()         { return "GMT_DUMMY_ECU_V1.0"; }

constexpr uint32_t CalBase           = RamBase + 0x200;
constexpr uint32_t AddrCalIdleRpm    = CalBase + 0x00;
constexpr uint32_t AddrCalRevLimit   = CalBase + 0x02;
constexpr uint32_t AddrCalFanOnTemp  = CalBase + 0x04;

inline QVector<ccp::SignalDef> measurementSignals()
{
    using ccp::DataType;
    return {
        {QStringLiteral("EngineSpeed"),  AddrEngineSpeed,  AddrExt, DataType::U16, 1.0,   0.0, QStringLiteral("rpm")},
        {QStringLiteral("CoolantTemp"),  AddrCoolantTemp,  AddrExt, DataType::I16, 0.1,   0.0, QStringLiteral("°C")},
        {QStringLiteral("BatteryVolt"),  AddrBatteryVolt,  AddrExt, DataType::U16, 0.001, 0.0, QStringLiteral("V")},
        {QStringLiteral("Throttle"),     AddrThrottle,     AddrExt, DataType::U8,  0.5,   0.0, QStringLiteral("%")},
        {QStringLiteral("Gear"),         AddrGear,         AddrExt, DataType::U8,  1.0,   0.0, QString()},
        {QStringLiteral("VehicleSpeed"), AddrVehicleSpeed, AddrExt, DataType::U16, 0.01,  0.0, QStringLiteral("km/h")},
        {QStringLiteral("OilPressure"),  AddrOilPressure,  AddrExt, DataType::U16, 0.01,  0.0, QStringLiteral("bar")},
        {QStringLiteral("Uptime"),       AddrUptime,       AddrExt, DataType::U32, 0.001, 0.0, QStringLiteral("s")},
    };
}

constexpr uint32_t AddrCntOperating  = RamBase + 0x20;
constexpr uint32_t AddrCntStarts     = RamBase + 0x24;
constexpr uint32_t AddrCntFaults     = RamBase + 0x28;
constexpr uint32_t AddrCntOdometer   = RamBase + 0x2C;
constexpr uint32_t CounterBase       = AddrCntOperating;
constexpr int      CounterCount      = 4;
enum CounterId : uint8_t { CntOperating = 0, CntStarts = 1, CntFaults = 2, CntOdometer = 3, CntAll = 0xFF };

constexpr uint32_t AddrRtcEpoch      = RamBase + 0x30;
constexpr uint32_t AddrRtcUtcOffset  = RamBase + 0x34;

constexpr uint32_t AddrSwVersion     = RamBase + 0x120;
constexpr int      SwVersionLen      = 16;

constexpr uint32_t AddrLogCount      = RamBase + 0x400;
constexpr uint32_t AddrLogRecords    = RamBase + 0x402;
constexpr int      LogRecordSize     = 8;
constexpr int      LogMax            = 64;

constexpr uint32_t FlashBase         = 0x00020000;
constexpr uint32_t FlashSize         = 0x8000;

enum EventCode : uint16_t {
    EvEngineStart     = 0x0001,
    EvFanOn           = 0x0101,
    EvLowBattery      = 0x0102,
    EvRtcSet          = 0x0201,
    EvCalChanged      = 0x0202,
    EvCounterReset    = 0x0203,
    EvSwUpdated       = 0x0204,
    EvLogCleared      = 0x0205,
};

inline QString eventText(uint16_t code, uint16_t data)
{
    switch (code) {
    case EvEngineStart: return QStringLiteral("Motor çalıştırıldı");
    case EvFanOn: return QStringLiteral("Soğutma fanı devreye girdi (%1 °C)").arg(data / 10.0, 0, 'f', 1);
    case EvLowBattery: return QStringLiteral("HATA: Düşük akü voltajı (%1 V)").arg(data / 1000.0, 0, 'f', 2);
    case EvRtcSet: return QStringLiteral("Saat (RTC) güncellendi");
    case EvCalChanged: return QStringLiteral("Kalibrasyon değiştirildi");
    case EvCounterReset:
        return data == CntAll ? QStringLiteral("Tüm sayaçlar sıfırlandı")
                              : QStringLiteral("Sayaç %1 sıfırlandı").arg(data);
    case EvSwUpdated: return QStringLiteral("Yazılım güncellendi");
    case EvLogCleared: return QStringLiteral("Kayıtlar silindi");
    }
    return QStringLiteral("Bilinmeyen olay 0x%1").arg(code, 4, 16, QLatin1Char('0'));
}

inline bool eventIsFault(uint16_t code) { return code == EvLowBattery; }

// DAQ olay kanalları
constexpr uint8_t EventCh10ms  = 0;
constexpr uint8_t EventCh100ms = 1;

} // namespace ecu
