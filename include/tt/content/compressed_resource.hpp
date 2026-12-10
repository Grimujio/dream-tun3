#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tt {
namespace compressed_resource_detail {

class Bits {
public:
    Bits(const uint8_t* data, size_t size) : next_(data), end_(data + size) {}
    unsigned read(unsigned count) {
        if (!count) return 0;
        if (count > 24) throw std::runtime_error("Compressed resource: invalid bit count");
        while (bits_ < count) {
            if (next_ == end_) throw std::runtime_error("Compressed resource: truncated bit stream");
            buffer_ |= uint64_t(*next_++) << bits_;
            bits_ += 8;
            ++loaded_;
        }
        const unsigned value = unsigned(buffer_ & ((uint64_t(1) << count) - 1));
        buffer_ >>= count;
        bits_ -= count;
        return value;
    }
    void align() {
        const unsigned drop = bits_ & 7;
        if (drop) {
            buffer_ >>= drop;
            bits_ -= drop;
        }
    }
    unsigned peek(unsigned count) {
        if (count > 24) throw std::runtime_error("Compressed resource: invalid peek count");
        while (bits_ < count && next_ != end_) {
            buffer_ |= uint64_t(*next_++) << bits_;
            bits_ += 8;
            ++loaded_;
        }
        return unsigned(buffer_ & ((uint64_t(1) << count) - 1));
    }
    void drop(unsigned count) {
        if (bits_ < count) throw std::runtime_error("Compressed resource: truncated bit stream");
        buffer_ >>= count;
        bits_ -= count;
    }
    size_t byte() const { return loaded_ - (bits_ + 7) / 8; }

private:
    const uint8_t* next_;
    const uint8_t* end_;
    uint64_t buffer_ = 0;
    unsigned bits_ = 0;
    size_t loaded_ = 0;
};

struct Huffman {
    std::array<unsigned, 16> counts{};
    std::vector<uint16_t> symbols;
    std::array<uint32_t, 512> table{};

    void build(const std::vector<uint8_t>& lengths, bool allow_incomplete = false) {
        counts.fill(0);
        table.fill(0);
        for (const auto length : lengths) {
            if (length > 15) throw std::runtime_error("Compressed resource: invalid Huffman length");
            ++counts[length];
        }
        int left = 1;
        for (unsigned length = 1; length <= 15; ++length) {
            left <<= 1;
            left -= counts[length];
            if (left < 0) throw std::runtime_error("Compressed resource: over-subscribed Huffman tree");
        }
        if (!allow_incomplete && left > 0)
            throw std::runtime_error("Compressed resource: incomplete Huffman tree");
        std::array<unsigned, 16> offsets{};
        for (unsigned length = 1; length < 15; ++length) offsets[length + 1] = offsets[length] + counts[length];
        symbols.assign(offsets[15] + counts[15], 0);
        for (size_t symbol = 0; symbol < lengths.size(); ++symbol)
            if (lengths[symbol]) symbols[offsets[lengths[symbol]]++] = uint16_t(symbol);
        unsigned code = 0;
        size_t index = 0;
        for (unsigned length = 1; length <= 15; ++length) {
            for (unsigned count = 0; count < counts[length]; ++count) {
                const auto symbol = symbols[index++];
                if (length <= 9) {
                    unsigned reversed = 0;
                    for (unsigned bit = 0; bit < length; ++bit)
                        reversed |= ((code >> bit) & 1u) << (length - 1 - bit);
                    for (unsigned suffix = 0; suffix < (1u << (9 - length)); ++suffix)
                        table[reversed | (suffix << length)] = (uint32_t(symbol) << 8) | length;
                }
                ++code;
            }
            code <<= 1;
        }
    }

    unsigned decode(Bits& bits) const {
        const auto entry = table[bits.peek(9) & 511];
        if (entry) {
            const auto length = entry & 0xff;
            bits.drop(length);
            return entry >> 8;
        }
        return decodeSlow(bits);
    }

    unsigned decodeSlow(Bits& bits) const {
        int code = 0, first = 0, index = 0;
        for (unsigned length = 1; length <= 15; ++length) {
            code |= int(bits.read(1));
            const int count = counts[length];
            if (code - first < count) return symbols[size_t(index + code - first)];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        throw std::runtime_error("Compressed resource: invalid Huffman code");
    }
};

inline uint32_t adler32(const std::vector<uint8_t>& data) {
    uint32_t first = 1, second = 0;
    for (const auto byte : data) {
        first = (first + byte) % 65521;
        second = (second + first) % 65521;
    }
    return (second << 16) | first;
}

inline std::string inflateZlib(std::string_view packed, size_t expected) {
    if (packed.size() < 6) throw std::runtime_error("Compressed resource: truncated zlib stream");
    const auto method = uint8_t(packed[0]), flags = uint8_t(packed[1]);
    if ((method & 15) != 8 || ((unsigned(method) << 8) | flags) % 31 != 0 || (flags & 32))
        throw std::runtime_error("Compressed resource: unsupported zlib header");
    Bits bits(reinterpret_cast<const uint8_t*>(packed.data()) + 2, packed.size() - 2);
    std::vector<uint8_t> output;
    output.reserve(expected);
    static constexpr std::array<uint16_t, 29> length_base{
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131,
        163, 195, 227, 258};
    static constexpr std::array<uint8_t, 29> length_extra{
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr std::array<uint16_t, 30> distance_base{
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049,
        3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr std::array<uint8_t, 30> distance_extra{
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    bool final = false;
    while (!final) {
        final = bits.read(1) != 0;
        const auto type = bits.read(2);
        if (type == 0) {
            bits.align();
            const unsigned length = bits.read(16), inverse = bits.read(16);
            if ((length ^ 0xffffu) != inverse) throw std::runtime_error("Compressed resource: invalid stored block");
            for (unsigned index = 0; index < length; ++index) output.push_back(uint8_t(bits.read(8)));
            continue;
        }
        if (type == 3) throw std::runtime_error("Compressed resource: invalid block type");
        Huffman literal, distance;
        if (type == 1) {
            std::vector<uint8_t> literal_lengths(288), distance_lengths(32, 5);
            for (unsigned symbol = 0; symbol < 144; ++symbol) literal_lengths[symbol] = 8;
            for (unsigned symbol = 144; symbol < 256; ++symbol) literal_lengths[symbol] = 9;
            for (unsigned symbol = 256; symbol < 280; ++symbol) literal_lengths[symbol] = 7;
            for (unsigned symbol = 280; symbol < 288; ++symbol) literal_lengths[symbol] = 8;
            literal.build(literal_lengths);
            distance.build(distance_lengths);
        } else {
            const unsigned literal_count = bits.read(5) + 257, distance_count = bits.read(5) + 1;
            const unsigned code_count = bits.read(4) + 4;
            static constexpr std::array<uint8_t, 19> order{
                16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            std::vector<uint8_t> code_lengths(19, 0);
            for (unsigned index = 0; index < code_count; ++index) code_lengths[order[index]] = uint8_t(bits.read(3));
            Huffman codes;
            codes.build(code_lengths);
            std::vector<uint8_t> lengths;
            lengths.reserve(literal_count + distance_count);
            while (lengths.size() < literal_count + distance_count) {
                const unsigned symbol = codes.decode(bits);
                if (symbol < 16) {
                    lengths.push_back(uint8_t(symbol));
                } else if (symbol == 16) {
                    if (lengths.empty()) throw std::runtime_error("Compressed resource: invalid repeat code");
                    const auto value = lengths.back();
                    for (unsigned repeat = bits.read(2) + 3; repeat; --repeat) lengths.push_back(value);
                } else if (symbol == 17) {
                    for (unsigned repeat = bits.read(3) + 3; repeat; --repeat) lengths.push_back(0);
                } else if (symbol == 18) {
                    for (unsigned repeat = bits.read(7) + 11; repeat; --repeat) lengths.push_back(0);
                } else {
                    throw std::runtime_error("Compressed resource: invalid code length");
                }
            }
            if (lengths.size() != literal_count + distance_count)
                throw std::runtime_error("Compressed resource: invalid code length count");
            std::vector<uint8_t> literal_lengths(lengths.begin(), lengths.begin() + literal_count);
            std::vector<uint8_t> distance_lengths(lengths.begin() + literal_count, lengths.end());
            if (literal_lengths[256] == 0) throw std::runtime_error("Compressed resource: missing end code");
            literal.build(literal_lengths);
            distance.build(distance_lengths, true);
        }
        for (;;) {
            const unsigned symbol = literal.decode(bits);
            if (symbol < 256) {
                output.push_back(uint8_t(symbol));
            } else if (symbol == 256) {
                break;
            } else {
                if (symbol > 285) throw std::runtime_error("Compressed resource: invalid length code");
                const unsigned index = symbol - 257;
                const unsigned length = length_base[index] + bits.read(length_extra[index]);
                const unsigned distance_symbol = distance.decode(bits);
                if (distance_symbol > 29) throw std::runtime_error("Compressed resource: invalid distance code");
                const unsigned back = distance_base[distance_symbol] + bits.read(distance_extra[distance_symbol]);
                if (back > output.size()) throw std::runtime_error("Compressed resource: distance outside output");
                for (unsigned copy = 0; copy < length; ++copy) output.push_back(output[output.size() - back]);
            }
            if (output.size() > expected) throw std::runtime_error("Compressed resource: output exceeds declared size");
        }
    }
    bits.align();
    const size_t trailer = bits.byte();
    if (trailer + 4 > packed.size() - 2) throw std::runtime_error("Compressed resource: missing Adler32");
    const auto* trailer_bytes = reinterpret_cast<const uint8_t*>(packed.data()) + 2 + trailer;
    const uint32_t checksum = (uint32_t(trailer_bytes[0]) << 24) | (uint32_t(trailer_bytes[1]) << 16) |
                              (uint32_t(trailer_bytes[2]) << 8) | uint32_t(trailer_bytes[3]);
    if (checksum != adler32(output)) throw std::runtime_error("Compressed resource: checksum mismatch");
    if (output.size() != expected) throw std::runtime_error("Compressed resource: size mismatch");
    return std::string(output.begin(), output.end());
}

} // namespace compressed_resource_detail

struct DecompressionKey {
    size_t size = 0;
    uint64_t first = 0;
    uint64_t second = 0;
    bool operator==(const DecompressionKey& other) const {
        return size == other.size && first == other.first && second == other.second;
    }
};

struct DecompressionKeyHash {
    size_t operator()(const DecompressionKey& key) const {
        return size_t(key.first ^ (key.second << 1) ^ (uint64_t(key.size) << 17));
    }
};

inline std::shared_ptr<const std::string> decompressResourceShared(std::string_view packed) {
    if (packed.size() < 8 || packed.substr(0, 4) != "TTZ1")
        return std::make_shared<const std::string>(packed);
    DecompressionKey key;
    key.size = packed.size();
    for (const auto byte : packed) {
        key.first = (key.first ^ uint8_t(byte)) * 1099511628211ull;
        key.second = (key.second + uint8_t(byte)) * 0x9e3779b97f4a7c15ull;
    }
    static std::mutex mutex;
    static std::unordered_map<DecompressionKey, std::weak_ptr<const std::string>, DecompressionKeyHash> cache;
    {
        std::lock_guard<std::mutex> lock(mutex);
        const auto found = cache.find(key);
        if (found != cache.end()) {
            if (auto value = found->second.lock()) return value;
        }
    }
    const auto* size_bytes = reinterpret_cast<const uint8_t*>(packed.data()) + 4;
    const uint32_t size = uint32_t(size_bytes[0]) | (uint32_t(size_bytes[1]) << 8) |
                          (uint32_t(size_bytes[2]) << 16) | (uint32_t(size_bytes[3]) << 24);
    if (size > 256u * 1024u * 1024u) throw std::runtime_error("Compressed resource: declared size too large");
    auto result = std::make_shared<const std::string>(compressed_resource_detail::inflateZlib(packed.substr(8), size));
    {
        std::lock_guard<std::mutex> lock(mutex);
        cache[key] = result;
    }
    return result;
}

inline std::string decompressResource(std::string_view packed) {
    return *decompressResourceShared(packed);
}

} // namespace tt
