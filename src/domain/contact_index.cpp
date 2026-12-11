#include "domain/contact_index.hpp"
#include "domain/utf8_utils.hpp"

#include <algorithm>
#include <utility>

namespace lab2 {

void ContactIndex::add(Contact contact, IndexKey key) {
    std::string letter = contact.bucket_letter(key);
    buckets_[std::move(letter)].push_back(std::move(contact));
    ++total_contacts_;
}

void ContactIndex::merge(ContactIndex&& other) {
    if (this == &other) {
        return;
    }
    for (auto& kv : other.buckets_) {
        auto& target = buckets_[kv.first];
        if (target.empty()) {
            target = std::move(kv.second);
        } else {
            target.reserve(target.size() + kv.second.size());
            for (auto& contact : kv.second) {
                target.push_back(std::move(contact));
            }
        }
    }
    total_contacts_ += other.total_contacts_;
    other.buckets_.clear();
    other.total_contacts_ = 0;
}

const std::vector<Contact>* ContactIndex::find_letter(std::string_view letter) const {
    const std::string normalized = first_letter_upper(letter);
    const auto it = buckets_.find(normalized);
    if (it == buckets_.end()) {
        return nullptr;
    }
    return &it->second;
}

std::vector<std::string> ContactIndex::sorted_keys() const {
    std::vector<std::string> keys;
    keys.reserve(buckets_.size());
    for (const auto& kv : buckets_) {
        keys.push_back(kv.first);
    }
    std::sort(keys.begin(), keys.end());
    return keys;
}

}
