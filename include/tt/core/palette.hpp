#pragma once
#include <array>
#include <cstdint>
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace tt {
// Most authored screens fit inline. Extended scene rows are contiguous too.
class Palette {
public:
    using value_type = uint32_t;
    using iterator = value_type*;
    using const_iterator = const value_type*;
    static constexpr size_t rowSize = 16;
    static constexpr size_t standardSize = 4 * rowSize;
    Palette() = default;
    explicit Palette(size_t count) {
        if(count < standardSize || count % rowSize || count / rowSize > 256)
            throw std::invalid_argument("Invalid scene colour rows");
        if(count > standardSize) expanded.resize(count);
    }
    size_t size() const { return expanded.empty() ? standardSize : expanded.size(); }
    iterator data() { return expanded.empty() ? common.data() : expanded.data(); }
    const_iterator data() const { return expanded.empty() ? common.data() : expanded.data(); }
    iterator begin() { return data(); }
    const_iterator begin() const { return data(); }
    iterator end() { return data() + size(); }
    const_iterator end() const { return data() + size(); }
    value_type& operator[](size_t i) { return data()[i]; }
    const value_type& operator[](size_t i) const { return data()[i]; }
    value_type& at(size_t i) { return expanded.empty() ? common.at(i) : expanded.at(i); }
    const value_type& at(size_t i) const { return expanded.empty() ? common.at(i) : expanded.at(i); }
    void fill(value_type color) { std::fill(begin(), end(), color); }
    bool operator==(const Palette& other) const { return std::equal(begin(), end(), other.begin(), other.end()); }
    bool operator!=(const Palette& other) const { return !(*this == other); }

private:
    std::array<uint32_t, standardSize> common{};
    std::vector<uint32_t> expanded;
};
inline constexpr uint32_t opaqueWhite = 0xffffff;
} // namespace tt
