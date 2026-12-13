#pragma once

// Tiny MessagePack reader, enough to read .gdr replay files saved by other bots.

#include <matjson.hpp>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace bgb::msgpack {

class Reader {
public:
    Reader(uint8_t const* data, size_t size) : m_data(data), m_size(size) {}

    std::optional<matjson::Value> read(int depth = 0) {
        if (depth > 64 || m_pos >= m_size) return std::nullopt;
        uint8_t b = m_data[m_pos++];

        if (b <= 0x7f) return matjson::Value(static_cast<int64_t>(b));
        if (b >= 0xe0) return matjson::Value(static_cast<int64_t>(static_cast<int8_t>(b)));
        if ((b & 0xf0) == 0x80) return this->readMap(b & 0x0f, depth);
        if ((b & 0xf0) == 0x90) return this->readArray(b & 0x0f, depth);
        if ((b & 0xe0) == 0xa0) return this->readStr(b & 0x1f);

        switch (b) {
            case 0xc0: return matjson::Value(nullptr);
            case 0xc2: return matjson::Value(false);
            case 0xc3: return matjson::Value(true);
            case 0xc4: { auto n = this->be<uint8_t>(); if (!n) return std::nullopt; return this->skipBin(*n); }
            case 0xc5: { auto n = this->be<uint16_t>(); if (!n) return std::nullopt; return this->skipBin(*n); }
            case 0xc6: { auto n = this->be<uint32_t>(); if (!n) return std::nullopt; return this->skipBin(*n); }
            case 0xca: {
                auto v = this->be<uint32_t>(); if (!v) return std::nullopt;
                float f; uint32_t u = *v; std::memcpy(&f, &u, 4);
                return matjson::Value(static_cast<double>(f));
            }
            case 0xcb: {
                auto v = this->be<uint64_t>(); if (!v) return std::nullopt;
                double d; uint64_t u = *v; std::memcpy(&d, &u, 8);
                return matjson::Value(d);
            }
            case 0xcc: { auto v = this->be<uint8_t>(); if (!v) return std::nullopt; return matjson::Value(static_cast<int64_t>(*v)); }
            case 0xcd: { auto v = this->be<uint16_t>(); if (!v) return std::nullopt; return matjson::Value(static_cast<int64_t>(*v)); }
            case 0xce: { auto v = this->be<uint32_t>(); if (!v) return std::nullopt; return matjson::Value(static_cast<int64_t>(*v)); }
            case 0xcf: { auto v = this->be<uint64_t>(); if (!v) return std::nullopt; return matjson::Value(static_cast<int64_t>(*v)); }
            case 0xd0: { auto v = this->be<uint8_t>(); if (!v) return std::nullopt; return matjson::Value(static_cast<int64_t>(static_cast<int8_t>(*v))); }
            case 0xd1: { auto v = this->be<uint16_t>(); if (!v) return std::nullopt; return matjson::Value(static_cast<int64_t>(static_cast<int16_t>(*v))); }
            case 0xd2: { auto v = this->be<uint32_t>(); if (!v) return std::nullopt; return matjson::Value(static_cast<int64_t>(static_cast<int32_t>(*v))); }
            case 0xd3: { auto v = this->be<uint64_t>(); if (!v) return std::nullopt; return matjson::Value(static_cast<int64_t>(*v)); }
            case 0xd9: { auto n = this->be<uint8_t>(); if (!n) return std::nullopt; return this->readStr(*n); }
            case 0xda: { auto n = this->be<uint16_t>(); if (!n) return std::nullopt; return this->readStr(*n); }
            case 0xdb: { auto n = this->be<uint32_t>(); if (!n) return std::nullopt; return this->readStr(*n); }
            case 0xdc: { auto n = this->be<uint16_t>(); if (!n) return std::nullopt; return this->readArray(*n, depth); }
            case 0xdd: { auto n = this->be<uint32_t>(); if (!n) return std::nullopt; return this->readArray(*n, depth); }
            case 0xde: { auto n = this->be<uint16_t>(); if (!n) return std::nullopt; return this->readMap(*n, depth); }
            case 0xdf: { auto n = this->be<uint32_t>(); if (!n) return std::nullopt; return this->readMap(*n, depth); }
            default: return std::nullopt; // ext types are not used by .gdr
        }
    }

private:
    uint8_t const* m_data;
    size_t m_size;
    size_t m_pos = 0;

    template <class T>
    std::optional<T> be() {
        if (m_pos + sizeof(T) > m_size) return std::nullopt;
        uint64_t v = 0;
        for (size_t i = 0; i < sizeof(T); i++) v = (v << 8) | m_data[m_pos + i];
        m_pos += sizeof(T);
        return static_cast<T>(v);
    }

    std::optional<matjson::Value> readStr(size_t n) {
        if (m_pos + n > m_size) return std::nullopt;
        std::string s(reinterpret_cast<char const*>(m_data + m_pos), n);
        m_pos += n;
        return matjson::Value(s);
    }

    std::optional<matjson::Value> skipBin(size_t n) {
        if (m_pos + n > m_size) return std::nullopt;
        m_pos += n;
        return matjson::Value(nullptr);
    }

    std::optional<matjson::Value> readArray(size_t n, int depth) {
        auto arr = matjson::Value::array();
        for (size_t i = 0; i < n; i++) {
            auto v = this->read(depth + 1);
            if (!v) return std::nullopt;
            arr.push(std::move(*v));
        }
        return arr;
    }

    std::optional<matjson::Value> readMap(size_t n, int depth) {
        auto obj = matjson::Value::object();
        for (size_t i = 0; i < n; i++) {
            auto k = this->read(depth + 1);
            if (!k) return std::nullopt;
            auto v = this->read(depth + 1);
            if (!v) return std::nullopt;
            std::string key;
            if (k->isString()) key = k->asString().unwrapOr("");
            else key = k->dump(0);
            obj[key] = std::move(*v);
        }
        return obj;
    }
};

} // namespace bgb::msgpack
