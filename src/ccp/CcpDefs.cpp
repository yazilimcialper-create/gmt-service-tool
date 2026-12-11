#include "CcpDefs.h"

namespace ccp {

QString cmdName(Cmd c)
{
    switch (c) {
    case Cmd::Connect: return QStringLiteral("CONNECT");
    case Cmd::SetMta: return QStringLiteral("SET_MTA");
    case Cmd::Dnload: return QStringLiteral("DNLOAD");
    case Cmd::Upload: return QStringLiteral("UPLOAD");
    case Cmd::Test: return QStringLiteral("TEST");
    case Cmd::StartStop: return QStringLiteral("START_STOP");
    case Cmd::Disconnect: return QStringLiteral("DISCONNECT");
    case Cmd::StartStopAll: return QStringLiteral("START_STOP_ALL");
    case Cmd::GetActiveCalPage: return QStringLiteral("GET_ACTIVE_CAL_PAGE");
    case Cmd::SetSStatus: return QStringLiteral("SET_S_STATUS");
    case Cmd::GetSStatus: return QStringLiteral("GET_S_STATUS");
    case Cmd::BuildChksum: return QStringLiteral("BUILD_CHKSUM");
    case Cmd::ShortUp: return QStringLiteral("SHORT_UP");
    case Cmd::ClearMemory: return QStringLiteral("CLEAR_MEMORY");
    case Cmd::SelectCalPage: return QStringLiteral("SELECT_CAL_PAGE");
    case Cmd::GetSeed: return QStringLiteral("GET_SEED");
    case Cmd::Unlock: return QStringLiteral("UNLOCK");
    case Cmd::GetDaqSize: return QStringLiteral("GET_DAQ_SIZE");
    case Cmd::SetDaqPtr: return QStringLiteral("SET_DAQ_PTR");
    case Cmd::WriteDaq: return QStringLiteral("WRITE_DAQ");
    case Cmd::ExchangeId: return QStringLiteral("EXCHANGE_ID");
    case Cmd::Program: return QStringLiteral("PROGRAM");
    case Cmd::Move: return QStringLiteral("MOVE");
    case Cmd::GetCcpVersion: return QStringLiteral("GET_CCP_VERSION");
    case Cmd::Program6: return QStringLiteral("PROGRAM_6");
    case Cmd::Dnload6: return QStringLiteral("DNLOAD_6");
    case Cmd::GmtSetRtc: return QStringLiteral("GMT_SET_RTC");
    case Cmd::GmtGetRtc: return QStringLiteral("GMT_GET_RTC");
    case Cmd::GmtResetCounter: return QStringLiteral("GMT_RESET_CNT");
    case Cmd::GmtClearLog: return QStringLiteral("GMT_CLEAR_LOG");
    case Cmd::GmtActivateSw: return QStringLiteral("GMT_ACTIVATE_SW");
    }
    return QStringLiteral("CMD_0x%1").arg(uint8_t(c), 2, 16, QLatin1Char('0'));
}

QString errName(Err e)
{
    switch (e) {
    case Err::Ack: return QStringLiteral("ACK");
    case Err::DaqOverload: return QStringLiteral("DAQ processor overload");
    case Err::CmdProcessorBusy: return QStringLiteral("command processor busy");
    case Err::DaqProcessorBusy: return QStringLiteral("DAQ processor busy");
    case Err::InternalTimeout: return QStringLiteral("internal timeout");
    case Err::KeyRequest: return QStringLiteral("key request");
    case Err::SessionStatusRequest: return QStringLiteral("session status request");
    case Err::ColdStartRequest: return QStringLiteral("cold start request");
    case Err::CalDataInitRequest: return QStringLiteral("cal. data init. request");
    case Err::DaqListInitRequest: return QStringLiteral("DAQ list init. request");
    case Err::CodeUpdateRequest: return QStringLiteral("code update request");
    case Err::UnknownCommand: return QStringLiteral("unknown command");
    case Err::CommandSyntax: return QStringLiteral("command syntax");
    case Err::ParameterOutOfRange: return QStringLiteral("parameter(s) out of range");
    case Err::AccessDenied: return QStringLiteral("access denied");
    case Err::Overload: return QStringLiteral("overload");
    case Err::AccessLocked: return QStringLiteral("access locked");
    case Err::ResourceNotAvailable: return QStringLiteral("resource/function not available");
    }
    return QStringLiteral("ERR_0x%1").arg(uint8_t(e), 2, 16, QLatin1Char('0'));
}

uint32_t crc32(const uint8_t *data, size_t len, uint32_t crc)
{
    crc = ~crc;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

} // namespace ccp
