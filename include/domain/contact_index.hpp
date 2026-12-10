#pragma once

#include "domain/contact.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace lab2 {

class ContactIndex {
public:
    void add(Contact contact, IndexKey key);
    void merge(ContactIndex&& other);

    const std::vector<Contact>* find_letter(std::string_view letter) const;
    std::vector<std::string> sorted_keys() const;

    const std::unordered_map<std::string, std::vector<Contact>>& buckets() const {
        return buckets_;
    }

    std::size_t total_contacts() const {
        return total_contacts_;
    }

    std::size_t bucket_count() const {
        return buckets_.size();
    }

private:
    std::unordered_map<std::string, std::vector<Contact>> buckets_;
    std::size_t total_contacts_ = 0;
};

}
