#pragma once

#include "gekko_types.h"

#include <algorithm>
#include <cstddef>
#include <iostream>
#include <vector>

namespace Gekko {
    struct Compression {

        static std::vector<uint8_t> RLEEncode(const uint8_t* data, u32 length) {
            std::vector<uint8_t> result;

            u32 idx = 0;
            u8 count = 0;

            while (idx < length) {
                count = 1;
                while (count != UINT8_MAX && idx + 1 < length && data[idx] == data[idx + 1]) {
                    idx++;
                    count++;
                }
                result.push_back(count);
                result.push_back(data[idx]);
                idx++;
            }
            return result;
        }

        // limit: the most bytes the caller can use; decoding stops there
        static std::vector<uint8_t> RLEDecode(const uint8_t* data, u32 length, size_t limit = SIZE_MAX) {
            std::vector<uint8_t> result;

            u32 idx = 0;

            while (idx + 1 < length && result.size() < limit) {
                const size_t count = std::min<size_t>(data[idx], limit - result.size());

                result.insert(result.end(), count, data[idx + 1]);

                idx += 2;
            }

            return result;
        }

        static std::vector<uint8_t> DeltaEncode(const uint8_t* data, u32 length, u32 stride) {
            std::vector<uint8_t> result(length);
            for (u32 i = 0; i < length; i++) {
                result[i] = i < stride ? data[i] : (uint8_t)(data[i] ^ data[i - stride]);
            }
            return result;
        }

        static std::vector<uint8_t> DeltaDecode(const uint8_t* data, u32 length, u32 stride) {
            std::vector<uint8_t> result(length);
            for (u32 i = 0; i < length; i++) {
                result[i] = i < stride ? data[i] : (uint8_t)(data[i] ^ result[i - stride]);
            }
            return result;
        }

        Compression() = delete;
    };
}
