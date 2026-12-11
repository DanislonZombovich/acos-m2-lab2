#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace lab2 {

std::string_view trim_ascii_whitespace(std::string_view sv);

std::uint32_t decode_first_codepoint(std::string_view sv, std::size_t& bytes_consumed);

std::string encode_codepoint(std::uint32_t cp);

std::uint32_t to_upper_codepoint(std::uint32_t cp);

std::string first_letter_upper(std::string_view sv);

}
