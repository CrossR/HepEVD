//
// JSON Writer
//
// A minimal, fast JSON writer, for the large outputs (i.e. the hit tables
// sent to the web UI). Everything else uses nlohmann::json, which is far
// easier to use, but much slower for hundreds of thousands of hits.
//
// It only writes: call the functions in the order the JSON should appear, and
// it adds the commas and colons. It does not check the result is valid.

#ifndef HEP_EVD_JSON_WRITER_H
#define HEP_EVD_JSON_WRITER_H

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace HepEVD {

class JsonWriter {
  public:
    void startObject() { this->open('{'); }
    void endObject() { this->close('}'); }
    void startArray() { this->open('['); }
    void endArray() { this->close(']'); }

    void key(std::string_view name) {
        this->beforeValue();
        this->writeString(name);
        m_out += ':';
        m_afterKey = true;
    }

    void string(std::string_view value) {
        this->beforeValue();
        this->writeString(value);
    }

    void boolean(const bool value) {
        this->beforeValue();
        m_out += value ? "true" : "false";
    }

    void integer(const uint64_t value) {
        this->beforeValue();
        char buffer[24];
        const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
        m_out.append(buffer, result.ptr);
    }

    // Write a number, as short as possible without losing anything.
    //
    // Most values (positions, energies) start out as floats, but are stored as
    // doubles, so printing them in full takes ~17 digits (e.g.
    // 196.85772705078125), where 9 significant digits give back exactly the
    // same float. That is a big part of the output size.
    void number(const double value) {
        this->beforeValue();

        // JSON has no NaN or infinity.
        if (!std::isfinite(value)) {
            m_out += "null";
            return;
        }

        char buffer[32];
        int length = 0;
        const float asFloat = static_cast<float>(value);

        if (static_cast<double>(asFloat) == value) {
            length = std::snprintf(buffer, sizeof(buffer), "%.9g", value);
        } else {
            // Otherwise, use the fewest digits that still read back the same.
            for (int precision = 15; precision <= 17; precision++) {
                length = std::snprintf(buffer, sizeof(buffer), "%.*g", precision, value);
                if (precision == 17 || std::strtod(buffer, nullptr) == value)
                    break;
            }
        }

        // snprintf follows the locale, which may use a comma for the decimal point.
        std::replace(buffer, buffer + length, ',', '.');
        m_out.append(buffer, static_cast<size_t>(length));
    }

    // Write some JSON that is already formatted, i.e. from nlohmann::json.
    void raw(std::string_view json) {
        this->beforeValue();
        m_out += json;
    }

    const std::string &str() const { return m_out; }
    std::string take() { return std::move(m_out); }

  private:
    void open(const char bracket) {
        this->beforeValue();
        m_out += bracket;
        m_isFirst.push_back(true);
    }

    void close(const char bracket) {
        m_out += bracket;
        m_isFirst.pop_back();
    }

    // Add a comma, unless this is the first item in an object or array, or
    // the value for a key.
    void beforeValue() {
        if (m_afterKey) {
            m_afterKey = false;
            return;
        }

        if (m_isFirst.empty())
            return;

        if (!m_isFirst.back())
            m_out += ',';
        m_isFirst.back() = false;
    }

    void writeString(std::string_view value) {
        static constexpr char hex[] = "0123456789abcdef";
        m_out += '"';

        for (const char c : value) {
            switch (c) {
            case '"':
                m_out += "\\\"";
                break;
            case '\\':
                m_out += "\\\\";
                break;
            case '\b':
                m_out += "\\b";
                break;
            case '\f':
                m_out += "\\f";
                break;
            case '\n':
                m_out += "\\n";
                break;
            case '\r':
                m_out += "\\r";
                break;
            case '\t':
                m_out += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    m_out += "\\u00";
                    m_out += hex[(c >> 4) & 0xF];
                    m_out += hex[c & 0xF];
                } else {
                    // Anything else (including UTF-8) is fine as it is.
                    m_out += c;
                }
            }
        }

        m_out += '"';
    }

    std::string m_out;
    std::vector<bool> m_isFirst;
    bool m_afterKey = false;
};

}; // namespace HepEVD

#endif // HEP_EVD_JSON_WRITER_H
