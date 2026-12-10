#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace lab2 {

enum class IndexKey {
    Surname,
    Name,
    Patronymic
};

struct Contact {
    std::string surname;
    std::string name;
    std::string patronymic;
    std::string phone;

    std::string format() const;
    std::string bucket_letter(IndexKey key) const;

    static std::optional<Contact> parse(std::string_view line);
};

std::optional<IndexKey> parse_index_key(std::string_view text);
std::string_view index_key_name(IndexKey key);

}
