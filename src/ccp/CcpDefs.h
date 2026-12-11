// CCP 2.1 (CAN Calibration Protocol) sabitleri ve yardımcı fonksiyonlar.
#pragma once

#include <cstddef>
#include <cstdint>
#include <QString>

namespace ccp {

enum class Cmd : uint8_t {
    Connect          = 0x01,
    SetMta           = 0x02,
    Dnload           = 0x03,
    Upload           = 0x04,
    Test             = 0x05,
    StartStop        = 0x06,
    Disconnect       = 0x07,
    StartStopAll     = 0x08,
    GetActiveCalPage = 0x09,
    SetSStatus       = 0x0C,
    GetSStatus       = 0x0D,
    BuildChksum      = 0x0E,
    ShortUp          = 0x0F,
    ClearMemory      = 0x10,
    SelectCalPage    = 0x11,
    GetSeed          = 0x12,
    Unlock           = 0x13,
    GetDaqSize       = 0x14,
    SetDaqPtr        = 0x15,
    WriteDaq         = 0x16,
    ExchangeId       = 0x17,
    Program          = 0x18,
    Move             = 0x19,
    GetCcpVersion    = 0x1B,
    Program6         = 0x22,
    Dnload6          = 0x23,
    // GMT'ye özel (üretici tanımlı) komutlar
    GmtSetRtc        = 0x40, // b2..5 UTC epoch (BE), b6..7 UTC farkı dakika (BE, işaretli)
    GmtGetRtc        = 0x41, // yanıt b3..6 epoch (BE)
    GmtResetCounter  = 0x42, // b2 sayaç no (0xFF = hepsi)  [CAL kilidi]
    GmtClearLog      = 0x43, // olay kayıtlarını sil          [CAL kilidi]
    GmtActivateSw    = 0x44, // flash yazılımını etkinleştir [PGM kilidi]
};

enum class Err : uint8_t {
    Ack                   = 0x00,
    DaqOverload           = 0x01,
    CmdProcessorBusy      = 0x10,
    DaqProcessorBusy      = 0x11,
    InternalTimeout       = 0x12,
    KeyRequest            = 0x18,
    SessionStatusRequest  = 0x19,
    ColdStartRequest      = 0x20,
    CalDataInitRequest    = 0x21,
    DaqListInitRequest    = 0x22,
    CodeUpdateRequest     = 0x23,
    UnknownCommand        = 0x30,
    CommandSyntax         = 0x31,
    ParameterOutOfRange   = 0x32,
    AccessDenied          = 0x33,
    Overload              = 0x34,
    AccessLocked          = 0x35,
    ResourceNotAvailable  = 0x36,
};

constexpr uint8_t PidCrm   = 0xFF;
constexpr uint8_t PidEvent = 0xFE;

constexpr uint8_t ResCal = 0x01;
constexpr uint8_t ResDaq = 0x02;
constexpr uint8_t ResPgm = 0x40;

constexpr int FrameLen   = 8;
constexpr int MaxOdtData = 7;

struct Config {
    uint32_t croId          = 0x700;
    uint32_t dtoId          = 0x701;
    uint16_t stationAddress = 0x0039;
    int      timeoutMs      = 200;
};

QString cmdName(Cmd c);

// GET_SEED / UNLOCK için GMT anahtar algoritması (sanal ECU ile ortak)
inline uint32_t gmtKeyFromSeed(uint32_t seed)
{
    uint32_t k = seed ^ 0x474D5421u;
    k = (k << 7) | (k >> 25);
    return k + 0x00001234u;
}

// CRC-32 (IEEE 802.3)
uint32_t crc32(const uint8_t *data, size_t len, uint32_t crc = 0);
QString errName(Err e);

inline void putBe32(uint8_t *p, uint32_t v)
{
    p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v);
}
inline uint32_t getBe32(const uint8_t *p)
{
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
inline void putLe16(uint8_t *p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline uint16_t getLe16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }
inline void putBe16(uint8_t *p, uint16_t v) { p[0] = uint8_t(v >> 8); p[1] = uint8_t(v); }
inline uint16_t getBe16(const uint8_t *p) { return uint16_t((p[0] << 8) | p[1]); }

} // namespace ccp
