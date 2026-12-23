#pragma once

#include "bwgame.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>

namespace port3ds { namespace detail {

inline void require_snapshot(bool valid) {
    if (!valid) throw std::runtime_error("Invalid mission snapshot");
}

// The integer encoding is independent of the machine's pointer size, padding
// and byte order. A loader supplies an upper bound before allocating a sequence.
class StateArchive {
    static constexpr size_t buf_cap_ = 65536;
    FILE* file_;
    bool reading_;
    unsigned version_;
    std::unique_ptr<uint8_t[]> buf_ = std::make_unique<uint8_t[]>(buf_cap_);
    size_t pos_ = 0;
    size_t end_ = 0;

    void flush_write() {
        if (pos_) {
            require_snapshot(std::fwrite(buf_.get(), 1, pos_, file_) == pos_);
            pos_ = 0;
        }
    }

    void write_bytes(const uint8_t* src, size_t size) {
        if (!size) return;
        if (size <= buf_cap_ - pos_) {
            std::memcpy(buf_.get() + pos_, src, size);
            pos_ += size;
            return;
        }
        flush_write();
        if (size >= buf_cap_) {
            require_snapshot(std::fwrite(src, 1, size, file_) == size);
        } else {
            std::memcpy(buf_.get(), src, size);
            pos_ = size;
        }
    }

    void read_bytes(uint8_t* dst, size_t size) {
        while (size) {
            if (pos_ < end_) {
                const size_t chunk = std::min(size, end_ - pos_);
                std::memcpy(dst, buf_.get() + pos_, chunk);
                pos_ += chunk;
                dst += chunk;
                size -= chunk;
            } else if (size >= buf_cap_) {
                require_snapshot(std::fread(dst, 1, size, file_) == size);
                return;
            } else {
                pos_ = 0;
                end_ = std::fread(buf_.get(), 1, buf_cap_, file_);
                require_snapshot(end_ > 0);
            }
        }
    }

    uint64_t integer(uint64_t value, unsigned width) {
        uint8_t raw[8];
        if (reading_) {
            read_bytes(raw, width);
            uint64_t result = 0;
            for (unsigned i = 0; i < width; ++i) result |= uint64_t(raw[i]) << (8 * i);
            return result;
        }
        for (unsigned i = 0; i < width; ++i) raw[i] = value >> (8 * i);
        write_bytes(raw, width);
        return value;
    }

public:
    StateArchive(FILE* file, bool reading, unsigned version = 2)
        : file_(file), reading_(reading), version_(version) {}
    bool reading() const { return reading_; }
    unsigned version() const { return version_; }

    void finish() {
        if (!reading_) {
            flush_write();
        } else if (pos_ < end_) {
            const long unread = long(end_ - pos_);
            pos_ = 0;
            end_ = 0;
            require_snapshot(std::fseek(file_, -unread, SEEK_CUR) == 0);
        } else {
            pos_ = 0;
            end_ = 0;
        }
    }

    void value(bool& value) {
        const auto encoded = integer(reading_ ? 0 : value, 1);
        require_snapshot(encoded <= 1);
        if (reading_) value = encoded != 0;
    }

    template<class T>
    typename std::enable_if<std::is_integral<T>::value && !std::is_same<T, bool>::value>::type
    value(T& value) {
        const unsigned width = sizeof(T) < 4 ? sizeof(T) : 8;
        const auto encoded = integer(reading_ ? 0 : uint64_t(value), width);
        if (!reading_) return;
        if (std::is_unsigned<T>::value) {
            require_snapshot(encoded <= uint64_t(std::numeric_limits<T>::max()));
        } else {
            const uint64_t positive_max = (uint64_t(1) << (width * 8 - 1)) - 1;
            const int64_t signed_value = encoded <= positive_max ? int64_t(encoded)
                : -1 - int64_t((encoded ^ (positive_max | (positive_max + 1))));
            require_snapshot(signed_value >= std::numeric_limits<T>::min() &&
                             signed_value <= std::numeric_limits<T>::max());
            value = static_cast<T>(signed_value);
            return;
        }
        value = static_cast<T>(encoded);
    }

    template<class T>
    typename std::enable_if<std::is_enum<T>::value>::type value(T& value) {
        int32_t encoded = reading_ ? 0 : static_cast<int32_t>(value);
        this->value(encoded);
        if (reading_) value = static_cast<T>(encoded);
    }

    template<size_t I, size_t F, bool Signed, bool Exact>
    void value(bwgame::fixed_point<I, F, Signed, Exact>& point) {
        using Raw = typename std::conditional<Signed, int64_t, uint64_t>::type;
        Raw raw = reading_ ? 0 : static_cast<Raw>(point.raw_value);
        value(raw);
        if (reading_) {
            using Native = typename bwgame::fixed_point<I,F,Signed,Exact>::raw_type;
            require_snapshot(raw >= std::numeric_limits<Native>::min() &&
                             raw <= std::numeric_limits<Native>::max());
            point.raw_value = static_cast<Native>(raw);
        }
    }

    template<class T>
    auto value(T& value) -> decltype(this->value(value.raw_value), void()) {
        this->value(value.raw_value);
    }

    template<class T> void value(bwgame::xy_t<T>& point) { fields(point.x, point.y); }
    template<class T> void value(bwgame::rect_t<T>& rect) { fields(rect.from, rect.to); }
    template<class T, class U> void value(std::pair<T, U>& pair) { fields(pair.first, pair.second); }

    template<class T, size_t N> void value(T (&array)[N]) {
        for (auto& item : array) value(item);
    }

    template<class T, size_t N> void value(std::array<T, N>& array) {
        for (auto& item : array) value(item);
    }

    template<class T, class Index, size_t N>
    void value(bwgame::type_indexed_array<T, Index, N>& array) {
        for (auto& item : array) value(item);
    }

    template<class... T> void fields(T&... items) {
        int unused[] = {0, (value(items), 0)...};
        (void)unused;
    }

    unsigned count(size_t current, unsigned limit) {
        require_snapshot(reading_ || current <= limit);
        unsigned count = reading_ ? 0 : unsigned(current);
        value(count);
        require_snapshot(count <= limit);
        return count;
    }

    template<class Sequence, class Element>
    void sequence(Sequence& sequence, unsigned limit, Element element) {
        const auto size = count(sequence.size(), limit);
        if (reading_) sequence.resize(size);
        for (auto& item : sequence) element(item);
    }

    template<class T, size_t N> void value(bwgame::static_vector<T, N>& values) {
        sequence(values, N, [&](T& item) { value(item); });
    }

    void value(bwgame::player_t& player) {
        fields(player.controller, player.race, player.force, player.color,
               player.initially_active, player.victory_state);
    }

    void value(bwgame::tile_t& tile) { fields(tile.visible, tile.explored, tile.flags); }
    void value(bwgame::location& location) { fields(location.area, location.elevation_flags); }

    void bytes(uint8_t* data, size_t size) {
        if (!size) return;
        if (reading_) read_bytes(data, size);
        else write_bytes(data, size);
    }
};

}}
