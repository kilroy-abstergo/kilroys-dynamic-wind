#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

namespace kilroy {
inline bool valid_factor(float f) noexcept { return std::isfinite(f) && f >= 0.0f && f <= 1.0f; }
inline float scale_input(float input, float factor) noexcept {
    // Native MAXSS still handles negatives and unusual inputs. At 100%, preserve bits.
    if (factor == 1.0f || !valid_factor(factor) || !std::isfinite(input) || input < 0.0f) return input;
    return input * factor;
}
inline float step_factor(float f, int direction) noexcept {
    const int percent = static_cast<int>(std::lround(f * 100.0f));
    return static_cast<float>(std::clamp(percent + direction * 5, 0, 100)) / 100.0f;
}
inline bool parse_factor(const char* text, float& out) noexcept {
    const auto space=[](char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
    while(space(*text))++text;
    const char* end=text+std::strlen(text);while(end>text&&space(end[-1]))--end;
    float value=0;
    const auto parsed=std::from_chars(text,end,value);
    if(parsed.ec!=std::errc{}||parsed.ptr!=end||!valid_factor(value))return false;
    out = value;
    return true;
}
inline std::uint64_t sample_pair(float input, float output) noexcept {
    std::uint32_t a, b;
    std::memcpy(&a, &input, sizeof a); std::memcpy(&b, &output, sizeof b);
    return static_cast<std::uint64_t>(a) | (static_cast<std::uint64_t>(b) << 32);
}
inline std::array<float, 2> unpack_pair(std::uint64_t value) noexcept {
    const auto a = static_cast<std::uint32_t>(value), b = static_cast<std::uint32_t>(value >> 32);
    std::array<float, 2> p{}; std::memcpy(&p[0], &a, 4); std::memcpy(&p[1], &b, 4); return p;
}
template<std::size_t N> inline bool prefix(const std::vector<std::uint8_t>& bytes, const std::uint8_t (&expected)[N]) {
    return bytes.size() >= N && std::equal(std::begin(expected), std::end(expected), bytes.begin());
}
inline bool base_contract(const std::vector<std::uint8_t>& bytes) {
    // Instruction contracts, not scanning signatures or game addresses.
    // Both place the base in XMM1; the taken branch computes XMM2 for path two.
    constexpr std::uint8_t modern[] = {0xc5,0xf8,0x57,0xc0,0x80,0x78,0x29,0x00,0x74,0x05,0xc5,0xfa,0x5f,0xc1,0xc3,0xc5,0xfa,0x5f,0xd1};
    constexpr std::uint8_t earlier[] = {0xc5,0xf8,0x57,0xc0,0x74,0x05,0xc5,0xfa,0x5f,0xc1,0xc3,0xc5,0xfa,0x5f,0xd1};
    return prefix(bytes, modern) || prefix(bytes, earlier);
}
inline bool second_contract(const std::vector<std::uint8_t>& bytes) {
    constexpr std::uint8_t expected[] = {0xc5,0xea,0x5f,0xc1,0xc3};
    return prefix(bytes, expected);
}
}
