#include "Measurement.h"

namespace ccp {

double decodeRaw(const SignalDef &s, const uint8_t *p)
{
    const int n = sizeOf(s.type);
    uint32_t u = 0;
    for (int i = 0; i < n; ++i) {
        const int idx = s.littleEndian ? (n - 1 - i) : i;
        u = (u << 8) | p[idx];
    }
    switch (s.type) {
    case DataType::U8: return double(uint8_t(u));
    case DataType::I8: return double(int8_t(uint8_t(u)));
    case DataType::U16: return double(uint16_t(u));
    case DataType::I16: return double(int16_t(uint16_t(u)));
    case DataType::U32: return double(u);
    case DataType::I32: return double(int32_t(u));
    }
    return 0.0;
}

} // namespace ccp
