#include "domain/contact.hpp"
#include "domain/utf8_utils.hpp"

#include <array>

namespace lab2 {

std::string Contact::format() const {
    return "{" + surname + "; " + name + "; " + patronymic + "; " + phone + "}";
}

std::string Contact::bucket_letter(IndexKey key) const {
    switch (key) {
    case IndexKey::Surname:
        return first_letter_upper(surname);
    case IndexKey::Name:
        return first_letter_upper(name);
    case IndexKey::Patronymic:
        return first_letter_upper(patronymic);
    }
    return "#";
}

std::optional<Contact> Contact::parse(std::string_view line) {
    std::string_view trimmed = trim_ascii_whitespace(line);
    if (trimmed.empty()) {
        return std::nullopt;
    }

    if (trimmed.front() == '{') {
        if (trimmed.back() != '}' || trimmed.size() < 2) {
            return std::nullopt;
        }
        trimmed.remove_prefix(1);
        trimmed.remove_suffix(1);
        trimmed = trim_ascii_whitespace(trimmed);
    } else if (trimmed.back() == '}') {
        return std::nullopt;
    }

    if (trimmed.find('{') != std::string_view::npos || trimmed.find('}') != std::string_view::npos) {
        return std::nullopt;
    }

    std::array<std::string_view, 4> fields;
    std::size_t field_idx = 0;
    std::size_t start = 0;

    while (field_idx < 3) {
        const std::size_t sep = trimmed.find(';', start);
        if (sep == std::string_view::npos) {
            return std::nullopt;
        }
        fields[field_idx++] = trim_ascii_whitespace(trimmed.substr(start, sep - start));
        start = sep + 1;
    }

    const std::string_view tail = trim_ascii_whitespace(trimmed.substr(start));
    if (tail.find(';') != std::string_view::npos) {
        return std::nullopt;
    }
    fields[3] = tail;

    if (fields[0].empty() || fields[1].empty() || fields[3].empty()) {
        return std::nullopt;
    }

    Contact c;
    c.surname = std::string(fields[0]);
    c.name = std::string(fields[1]);
    c.patronymic = std::string(fields[2]);
    c.phone = std::string(fields[3]);
    return c;
}

std::optional<IndexKey> parse_index_key(std::string_view text) {
    if (text == "surname") {
        return IndexKey::Surname;
    }
    if (text == "name") {
        return IndexKey::Name;
    }
    if (text == "patronymic") {
        return IndexKey::Patronymic;
    }
    return std::nullopt;
}

std::string_view index_key_name(IndexKey key) {
    switch (key) {
    case IndexKey::Surname:
        return "surname";
    case IndexKey::Name:
        return "name";
    case IndexKey::Patronymic:
        return "patronymic";
    }
    return "surname";
}

}
