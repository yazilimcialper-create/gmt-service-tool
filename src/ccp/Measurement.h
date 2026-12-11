// Ölçüm sinyali tanımı (gerçek araçta A2L dosyasından gelir).
#pragma once

#include <cstdint>
#include <QString>
#include <QVector>

namespace ccp {

enum class DataType : uint8_t { U8, I8, U16, I16, U32, I32 };

inline int sizeOf(DataType t)
{
    switch (t) {
    case DataType::U8: case DataType::I8: return 1;
    case DataType::U16: case DataType::I16: return 2;
    case DataType::U32: case DataType::I32: return 4;
    }
    return 1;
}

struct SignalDef {
    QString  name;
    uint32_t address = 0;
    uint8_t  addrExt = 0;
    DataType type = DataType::U8;
    double   factor = 1.0;
    double   offset = 0.0;
    QString  unit;
    bool     littleEndian = true;
};

double decodeRaw(const SignalDef &s, const uint8_t *p);
inline double toPhysical(const SignalDef &s, double raw) { return raw * s.factor + s.offset; }

} // namespace ccp
