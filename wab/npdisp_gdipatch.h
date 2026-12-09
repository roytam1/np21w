/* GDIパッチのシグネチャ照合（未適用コードのみ） */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace npdisp_gdipatch {
enum PatchBits {
    PATTERN_DDB = 1,
    BRUSH_REUSE = 2,
    MEMDC_DELETE = 4,
    ALL = 7
};

enum Status {
    NOT_FOUND,
    AMBIGUOUS,
    ORIGINAL,
    INVALID
};

enum { HASH_SIZE = 32, MAX_REPLACEMENT_SIZE = 256 };

struct Signature {
    const unsigned char* hash;
    const unsigned char* mask;
    size_t length;
    size_t offset;
    size_t replacementLength;
};

struct Match {
    Status status;
    size_t offset;
};

struct Replacement {
    size_t length;
    unsigned char bytes[MAX_REPLACEMENT_SIZE];
};

// マスクで除外したバイトを0にしてSHA-256を計算する。
// ホストOSの暗号化APIには依存しない。
static inline uint32_t rotateRight(uint32_t value, unsigned int count)
{
    return (value >> count) | (value << (32 - count));
}

static inline void maskedHash(unsigned char* hash, const unsigned char* code,
    const unsigned char* mask, size_t length)
{
    static const uint32_t k[64] = {
        0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
        0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
        0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
        0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
        0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
        0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
        0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
        0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
    };
    uint32_t state[8] = {
        0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
    };
    const size_t paddedLength = (length + 9 + 63) & ~(size_t)63;
    const uint64_t bitLength = (uint64_t)length * 8;
    for (size_t base = 0; base < paddedLength; base += 64) {
        uint32_t w[64];
        for (size_t j = 0; j < 16; ++j) {
            uint32_t word = 0;
            for (size_t b = 0; b < 4; ++b) {
                const size_t pos = base + j * 4 + b;
                unsigned char value = 0;
                if (pos < length) {
                    value = code[pos] & mask[pos];
                } else if (pos == length) {
                    value = 0x80;
                } else if (pos >= paddedLength - 8) {
                    value = (unsigned char)(bitLength >> ((paddedLength - 1 - pos) * 8));
                }
                word = (word << 8) | value;
            }
            w[j] = word;
        }
        for (size_t j = 16; j < 64; ++j) {
            const uint32_t x = w[j - 15], y = w[j - 2];
            const uint32_t s0 = rotateRight(x, 7) ^ rotateRight(x, 18) ^ (x >> 3);
            const uint32_t s1 = rotateRight(y, 17) ^ rotateRight(y, 19) ^ (y >> 10);
            w[j] = w[j - 16] + s0 + w[j - 7] + s1;
        }
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (size_t j = 0; j < 64; ++j) {
            const uint32_t s1 = rotateRight(e, 6) ^ rotateRight(e, 11) ^ rotateRight(e, 25);
            const uint32_t ch = (e & f) ^ (~e & g);
            const uint32_t t1 = h + s1 + ch + k[j] + w[j];
            const uint32_t s0 = rotateRight(a, 2) ^ rotateRight(a, 13) ^ rotateRight(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2 = s0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }
    for (size_t j = 0; j < HASH_SIZE; ++j) {
        hash[j] = (unsigned char)(state[j / 4] >> (24 - (j % 4) * 8));
    }
}

struct Plan {
    Match pattern;
    Match brush;
    Match memdc;
    unsigned int ready;
};

static inline bool matched(const Match& match)
{
    return match.status == ORIGINAL;
}
}
