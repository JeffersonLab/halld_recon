#include "SafeTensors.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace ilreco_ai {

namespace {

// A JSON value of the subset the safetensors header uses: a string, an integer, an array of integers, or an object.
struct JsonValue {
    enum Kind { kString, kInteger, kIntArray, kObject } kind = kString;
    std::string text;
    int64_t integer = 0;
    std::vector<int64_t> integers;
    // object members in file order, as two lists: a std::pair with the incomplete JsonValue is not allowed
    std::vector<std::string> keys;
    std::vector<JsonValue> values;
};

class JsonParser {
public:
    JsonParser(const std::string& text, const std::string& where) : m_s(text), m_where(where) {}

    JsonValue ParseDocument() {
        JsonValue v = ParseValue(0);
        SkipSpace();
        if (m_p != m_s.size()) Fail("text after the end of the header object");
        if (v.kind != JsonValue::kObject) Fail("the header is no object");
        return v;
    }

private:
    [[noreturn]] void Fail(const std::string& what) const {
        throw std::runtime_error("SafeTensors: " + m_where + ": bad header (" + what + ") at byte " + std::to_string(m_p));
    }
    void SkipSpace() {
        while (m_p < m_s.size() && (m_s[m_p] == ' ' || m_s[m_p] == '\t' || m_s[m_p] == '\n' || m_s[m_p] == '\r')) ++m_p;
    }
    char Peek() {
        SkipSpace();
        if (m_p >= m_s.size()) Fail("unexpected end");
        return m_s[m_p];
    }
    void Expect(char c) {
        if (Peek() != c) Fail(std::string("expected '") + c + "'");
        ++m_p;
    }

    JsonValue ParseValue(int depth) {
        if (depth > 4) Fail("nested too deep");
        const char c = Peek();
        JsonValue v;
        if (c == '{') {
            v.kind = JsonValue::kObject;
            ++m_p;
            if (Peek() == '}') { ++m_p; return v; }
            while (true) {
                if (Peek() != '"') Fail("expected a key");
                std::string key = ParseString();
                Expect(':');
                JsonValue value = ParseValue(depth + 1);
                v.keys.push_back(key); v.values.push_back(std::move(value));
                const char d = Peek();
                ++m_p;
                if (d == '}') break;
                if (d != ',') Fail("expected ',' or '}'");
            }
        } else if (c == '[') {
            v.kind = JsonValue::kIntArray;
            ++m_p;
            if (Peek() == ']') { ++m_p; return v; }
            while (true) {
                v.integers.push_back(ParseInteger());
                const char d = Peek();
                ++m_p;
                if (d == ']') break;
                if (d != ',') Fail("expected ',' or ']'");
            }
        } else if (c == '"') {
            v.kind = JsonValue::kString;
            v.text = ParseString();
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            v.kind = JsonValue::kInteger;
            v.integer = ParseInteger();
        } else {
            Fail("unsupported value");
        }
        return v;
    }

    int64_t ParseInteger() {
        SkipSpace();
        const size_t start = m_p;
        if (m_p < m_s.size() && m_s[m_p] == '-') ++m_p;
        const size_t digits = m_p;
        while (m_p < m_s.size() && m_s[m_p] >= '0' && m_s[m_p] <= '9') ++m_p;
        if (m_p == digits) Fail("expected an integer");
        if (m_p < m_s.size() && (m_s[m_p] == '.' || m_s[m_p] == 'e' || m_s[m_p] == 'E')) Fail("expected an integer, found a real number");
        errno = 0;
        const long long value = std::strtoll(m_s.c_str() + start, nullptr, 10);
        if (errno == ERANGE) Fail("integer out of range");
        return value;
    }

    static int HexDigit(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    std::string ParseString() {
        Expect('"');
        std::string out;
        while (true) {
            if (m_p >= m_s.size()) Fail("unterminated string");
            const char c = m_s[m_p++];
            if (c == '"') break;
            if (c != '\\') { out += c; continue; }
            if (m_p >= m_s.size()) Fail("unterminated escape");
            const char e = m_s[m_p++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {   // a code point of the basic plane, written out as UTF-8 (pairs of surrogates are not needed here)
                    if (m_p + 4 > m_s.size()) Fail("short \\u escape");
                    unsigned cp = 0;
                    for (int k = 0; k < 4; ++k) {
                        const int h = HexDigit(m_s[m_p++]);
                        if (h < 0) Fail("bad \\u escape");
                        cp = cp * 16 + (unsigned)h;
                    }
                    if (cp >= 0xD800 && cp <= 0xDFFF) Fail("surrogate \\u escape");
                    if (cp < 0x80) {
                        out += (char)cp;
                    } else if (cp < 0x800) {
                        out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F));
                    } else {
                        out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
                    }
                    break;
                }
                default: Fail("bad escape");
            }
        }
        return out;
    }

    const std::string& m_s;
    const std::string& m_where;
    size_t m_p = 0;
};

const JsonValue* Member(const JsonValue& object, const std::string& key) {
    for (size_t i = 0; i < object.keys.size(); ++i)
        if (object.keys[i] == key) return &object.values[i];
    return nullptr;
}

}  // namespace

SafeTensors::SafeTensors(const std::string& path) : m_path(path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("SafeTensors: cannot read " + path);
    in.seekg(0, std::ios::end);
    const uint64_t file_size = (uint64_t)in.tellg();
    in.seekg(0, std::ios::beg);

    unsigned char len_bytes[8];
    if (file_size < 8 || !in.read(reinterpret_cast<char*>(len_bytes), 8)) throw std::runtime_error("SafeTensors: " + path + ": too short");
    uint64_t header_len = 0;
    for (int k = 7; k >= 0; --k) header_len = (header_len << 8) | len_bytes[k];   // little endian
    if (header_len > file_size - 8) throw std::runtime_error("SafeTensors: " + path + ": header length beyond the end of the file");
    std::string header(header_len, '\0');
    if (!in.read(&header[0], (std::streamsize)header_len)) throw std::runtime_error("SafeTensors: " + path + ": truncated header");
    const uint64_t data_size = file_size - 8 - header_len;
    std::vector<char> data(data_size);
    if (data_size > 0 && !in.read(data.data(), (std::streamsize)data_size)) throw std::runtime_error("SafeTensors: " + path + ": truncated data");

    const JsonValue root = JsonParser(header, path).ParseDocument();
    const uint32_t probe = 1;
    unsigned char first_byte;
    std::memcpy(&first_byte, &probe, 1);
    if (first_byte != 1) throw std::runtime_error("SafeTensors: this reader needs a little-endian machine");

    for (size_t k = 0; k < root.keys.size(); ++k) {
        const std::string& name = root.keys[k];
        const JsonValue& v = root.values[k];
        if (v.kind != JsonValue::kObject) throw std::runtime_error("SafeTensors: " + path + ": entry " + name + " is no object");
        if (name == "__metadata__") {
            for (size_t i = 0; i < v.keys.size(); ++i) {
                if (v.values[i].kind != JsonValue::kString) throw std::runtime_error("SafeTensors: " + path + ": metadata " + v.keys[i] + " is no string");
                m_metadata[v.keys[i]] = v.values[i].text;
            }
            continue;
        }
        const JsonValue* dtype = Member(v, "dtype");
        const JsonValue* shape = Member(v, "shape");
        const JsonValue* offsets = Member(v, "data_offsets");
        if (!dtype || dtype->kind != JsonValue::kString || !shape || shape->kind != JsonValue::kIntArray ||
            !offsets || offsets->kind != JsonValue::kIntArray || offsets->integers.size() != 2)
            throw std::runtime_error("SafeTensors: " + path + ": tensor " + name + " lacks dtype, shape or data_offsets");
        if (dtype->text != "F32") throw std::runtime_error("SafeTensors: " + path + ": tensor " + name + " has dtype " + dtype->text + ", only F32 is read");
        uint64_t count = 1;
        for (int64_t d : shape->integers) {
            if (d < 0) throw std::runtime_error("SafeTensors: " + path + ": tensor " + name + " has a negative dimension");
            count *= (uint64_t)d;
        }
        const int64_t begin = offsets->integers[0], end = offsets->integers[1];
        if (begin < 0 || end < begin || (uint64_t)end > data_size)
            throw std::runtime_error("SafeTensors: " + path + ": tensor " + name + " has offsets outside the data");
        if ((uint64_t)(end - begin) != 4 * count)
            throw std::runtime_error("SafeTensors: " + path + ": tensor " + name + " has " + std::to_string(end - begin) + " bytes for " + std::to_string(count) + " values");
        Tensor t;
        t.shape = shape->integers;
        t.values.resize(count);
        for (uint64_t k = 0; k < count; ++k) {
            float f;
            std::memcpy(&f, data.data() + begin + 4 * k, 4);
            t.values[k] = f;
        }
        if (!m_tensors.emplace(name, std::move(t)).second) throw std::runtime_error("SafeTensors: " + path + ": tensor " + name + " twice");
    }
}

const SafeTensors::Tensor& SafeTensors::Get(const std::string& name) const {
    auto it = m_tensors.find(name);
    if (it == m_tensors.end()) throw std::runtime_error("SafeTensors: " + m_path + ": no tensor " + name);
    return it->second;
}

const SafeTensors::Tensor& SafeTensors::Get(const std::string& name, const std::vector<int64_t>& shape) const {
    const Tensor& t = Get(name);
    if (t.shape != shape) {
        auto text = [](const std::vector<int64_t>& s) {
            std::string r = "[";
            for (size_t k = 0; k < s.size(); ++k) r += (k ? ", " : "") + std::to_string(s[k]);
            return r + "]";
        };
        throw std::runtime_error("SafeTensors: " + m_path + ": tensor " + name + " has shape " + text(t.shape) + ", expected " + text(shape));
    }
    return t;
}

const std::string& SafeTensors::Meta(const std::string& key) const {
    auto it = m_metadata.find(key);
    if (it == m_metadata.end()) throw std::runtime_error("SafeTensors: " + m_path + ": no metadata " + key);
    return it->second;
}

long SafeTensors::MetaInt(const std::string& key) const {
    const std::string& s = Meta(key);
    char* end = nullptr;
    errno = 0;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (s.empty() || *end != '\0' || errno == ERANGE) throw std::runtime_error("SafeTensors: " + m_path + ": metadata " + key + " = '" + s + "' is no integer");
    return v;
}

double SafeTensors::MetaDouble(const std::string& key) const {
    const std::string& s = Meta(key);
    char* end = nullptr;
    errno = 0;
    const double v = std::strtod(s.c_str(), &end);
    if (s.empty() || *end != '\0' || errno == ERANGE) throw std::runtime_error("SafeTensors: " + m_path + ": metadata " + key + " = '" + s + "' is no number");
    return v;
}

}  // namespace ilreco_ai
