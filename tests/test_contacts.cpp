#include "domain/contact.hpp"
#include "domain/contact_index.hpp"
#include "domain/contact_task.hpp"
#include "domain/utf8_utils.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

void check_true(bool cond, const char* msg, int line) {
    if (!cond) {
        std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
        std::exit(1);
    }
}

#define CHECK(expr) check_true(static_cast<bool>(expr), #expr, __LINE__)

void test_utf8_cyrillic_and_ascii() {
    CHECK(lab2::first_letter_upper("ivanov") == "I");
    CHECK(lab2::first_letter_upper("  Smith") == "S");
    CHECK(lab2::first_letter_upper("\xD0\xB8\xD0\xB2\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2") == "\xD0\x98");
    CHECK(lab2::first_letter_upper("\xD0\x81\xD0\xBB\xD0\xBA\xD0\xB8\xD0\xBD") == "\xD0\x81");
    CHECK(lab2::first_letter_upper("\xD1\x91\xD0\xB6\xD0\xB8\xD0\xBA\xD0\xBE\xD0\xB2") == "\xD0\x81");
    CHECK(lab2::first_letter_upper("\xD1\x96\xD0\xB2\xD0\xB0\xD0\xBD") == "\xD0\x86");
    CHECK(lab2::first_letter_upper("\xD1\x97\xD0\xB6\xD0\xB0\xD0\xBA") == "\xD0\x87");
    CHECK(lab2::first_letter_upper("\xD1\x94\xD0\xB2\xD0\xB3\xD0\xB5\xD0\xBD") == "\xD0\x84");
    CHECK(lab2::first_letter_upper("\xD2\x91\xD1\x83\xD0\xB4\xD0\xB7\xD1\x8C") == "\xD2\x90");
    CHECK(lab2::first_letter_upper("   ") == "#");
    CHECK(lab2::first_letter_upper("\xF4\x90\x80\x80") == "#");
    CHECK(lab2::first_letter_upper("\xED\xA0\x80") == "#");
    CHECK(lab2::first_letter_upper("\xC0\xAF") == "#");
}

void test_contact_parse_and_format() {
    const auto c1 = lab2::Contact::parse("{\xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2; \xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD; \xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2\xD0\xB8\xD1\x87; +7-999-111-22-33}\r");
    CHECK(c1.has_value());
    CHECK(c1->surname == "\xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2");
    CHECK(c1->name == "\xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD");
    CHECK(c1->patronymic == "\xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2\xD0\xB8\xD1\x87");
    CHECK(c1->phone == "+7-999-111-22-33");
    CHECK(c1->bucket_letter(lab2::IndexKey::Surname) == "\xD0\x98");
    CHECK(c1->format() == "{\xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2; \xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD; \xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2\xD0\xB8\xD1\x87; +7-999-111-22-33}");

    const auto c2 = lab2::Contact::parse("Petrov; Petr; ; +70000000001");
    CHECK(c2.has_value());
    CHECK(c2->patronymic.empty());
    CHECK(c2->bucket_letter(lab2::IndexKey::Patronymic) == "#");

    CHECK(!lab2::Contact::parse("").has_value());
    CHECK(!lab2::Contact::parse("{A; B; C}").has_value());
    CHECK(!lab2::Contact::parse("{A; B; C; D; E}").has_value());
    CHECK(!lab2::Contact::parse("{; B; C; +7}").has_value());
    CHECK(!lab2::Contact::parse("{A; B; C; +7").has_value());
    CHECK(!lab2::Contact::parse("A; B; C; +7}").has_value());
    CHECK(!lab2::Contact::parse("{A; {B}; C; +7}").has_value());
}

void test_contact_index_merge_and_lookup() {
    lab2::ContactIndex idx1;
    lab2::ContactIndex idx2;

    idx1.add({"Ivanov", "Ivan", "Ivanovich", "+7001"}, lab2::IndexKey::Surname);
    idx1.add({"Petrov", "Petr", "Petrovich", "+7002"}, lab2::IndexKey::Surname);
    idx2.add({"ivanova", "Anna", "Sergeevna", "+7003"}, lab2::IndexKey::Surname);

    idx1.merge(std::move(idx2));
    CHECK(idx1.total_contacts() == 3);
    CHECK(idx1.bucket_count() == 2);
    CHECK(idx2.total_contacts() == 0);

    const auto* i_bucket = idx1.find_letter("i");
    CHECK(i_bucket != nullptr && i_bucket->size() == 2);
    const auto* p_bucket = idx1.find_letter("P");
    CHECK(p_bucket != nullptr && p_bucket->size() == 1);
    CHECK(idx1.find_letter("Z") == nullptr);

    auto& self_ref = idx1;
    idx1.merge(std::move(self_ref));
    CHECK(idx1.total_contacts() == 3);
    CHECK(idx1.bucket_count() == 2);
}

void test_contact_chunk_task() {
    std::vector<std::string> lines = {
        "{Sidorov; Sidr; Sidorovich; +7111}",
        "bad line",
        "{Smirnov; Alex; Olegovich; +7222}"
    };
    lab2::ContactChunkTask task(42, std::move(lines), lab2::IndexKey::Surname);
    CHECK(task.id() == 42);
    CHECK(task.description() == "chunk#42 (3 lines)");
    CHECK(task.process());
    CHECK(task.description() == "chunk#42 (3 lines)");
    CHECK(task.parsed_count() == 2);
    CHECK(task.invalid_count() == 1);
    const auto* s_bucket = task.local_index().find_letter("S");
    CHECK(s_bucket != nullptr && s_bucket->size() == 2);

    CHECK(lab2::parse_index_key("surname") == lab2::IndexKey::Surname);
    CHECK(lab2::parse_index_key("name") == lab2::IndexKey::Name);
    CHECK(lab2::parse_index_key("patronymic") == lab2::IndexKey::Patronymic);
    CHECK(!lab2::parse_index_key("phone").has_value());
}

}

int main() {
    test_utf8_cyrillic_and_ascii();
    test_contact_parse_and_format();
    test_contact_index_merge_and_lookup();
    test_contact_chunk_task();
    std::cout << "test_contacts: all tests passed\n";
    return 0;
}
