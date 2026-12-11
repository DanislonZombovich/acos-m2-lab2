#include "domain/utf8_utils.hpp"

namespace lab2 {

std::string_view trim_ascii_whitespace(std::string_view sv) {
    while (!sv.empty() &&
           (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() &&
           (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1);
    }
    return sv;
}

std::uint32_t decode_first_codepoint(std::string_view sv, std::size_t& bytes_consumed) {
    bytes_consumed = 0;
    if (sv.empty()) {
        return 0;
    }

    const unsigned char b0 = static_cast<unsigned char>(sv[0]);
    if ((b0 & 0x80u) == 0u) {
        bytes_consumed = 1;
        return b0;
    }
    if ((b0 & 0xE0u) == 0xC0u && sv.size() >= 2) {
        const unsigned char b1 = static_cast<unsigned char>(sv[1]);
        if ((b1 & 0xC0u) == 0x80u) {
            const std::uint32_t cp = ((static_cast<std::uint32_t>(b0 & 0x1Fu) << 6) |
                                      static_cast<std::uint32_t>(b1 & 0x3Fu));
            if (cp >= 0x80u) {
                bytes_consumed = 2;
                return cp;
            }
        }
    }
    if ((b0 & 0xF0u) == 0xE0u && sv.size() >= 3) {
        const unsigned char b1 = static_cast<unsigned char>(sv[1]);
        const unsigned char b2 = static_cast<unsigned char>(sv[2]);
        if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
            const std::uint32_t cp = ((static_cast<std::uint32_t>(b0 & 0x0Fu) << 12) |
                                      (static_cast<std::uint32_t>(b1 & 0x3Fu) << 6) |
                                      static_cast<std::uint32_t>(b2 & 0x3Fu));
            if (cp >= 0x800u && !(cp >= 0xD800u && cp <= 0xDFFFu)) {
                bytes_consumed = 3;
                return cp;
            }
        }
    }
    if ((b0 & 0xF8u) == 0xF0u && sv.size() >= 4) {
        const unsigned char b1 = static_cast<unsigned char>(sv[1]);
        const unsigned char b2 = static_cast<unsigned char>(sv[2]);
        const unsigned char b3 = static_cast<unsigned char>(sv[3]);
        if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u) {
            const std::uint32_t cp = ((static_cast<std::uint32_t>(b0 & 0x07u) << 18) |
                                      (static_cast<std::uint32_t>(b1 & 0x3Fu) << 12) |
                                      (static_cast<std::uint32_t>(b2 & 0x3Fu) << 6) |
                                      static_cast<std::uint32_t>(b3 & 0x3Fu));
            if (cp >= 0x10000u && cp <= 0x10FFFFu) {
                bytes_consumed = 4;
                return cp;
            }
        }
    }

    bytes_consumed = 1;
    return 0xFFFDu;
}

std::string encode_codepoint(std::uint32_t cp) {
    std::string out;
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | ((cp >> 18) & 0x07u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
    return out;
}

std::uint32_t to_upper_codepoint(std::uint32_t cp) {
    if (cp >= static_cast<std::uint32_t>('a') && cp <= static_cast<std::uint32_t>('z')) {
        return cp - 0x20u;
    }
    if (cp >= 0x0430u && cp <= 0x044Fu) {
        return cp - 0x20u;
    }
    if (cp >= 0x0450u && cp <= 0x045Fu) {
        return cp - 0x50u;
    }
    if (cp == 0x0491u) {
        return 0x0490u;
    }
    return cp;
}

std::string first_letter_upper(std::string_view sv) {
    const std::string_view trimmed = trim_ascii_whitespace(sv);
    if (trimmed.empty()) {
        return "#";
    }
    std::size_t consumed = 0;
    const std::uint32_t cp = decode_first_codepoint(trimmed, consumed);
    if (consumed == 0 || cp == 0u || cp == 0xFFFDu) {
        return "#";
    }
    return encode_codepoint(to_upper_codepoint(cp));
}

}
