#include "io/stream_io.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void check_true(bool cond, const char* msg, int line) {
    if (!cond) {
        std::cerr << "Assertion failed at line " << line << ": " << msg << '\n';
        std::exit(1);
    }
}

#define CHECK(expr) check_true(static_cast<bool>(expr), #expr, __LINE__)

std::filesystem::path make_temp_dir(const std::string& name) {
    const auto base = std::filesystem::temp_directory_path() / ("acos_lab2_test_" + name);
    std::error_code ec;
    std::filesystem::remove_all(base, ec);
    std::filesystem::create_directories(base);
    return base;
}

void test_end_to_end_generated_dataset() {
    const auto dir = make_temp_dir("e2e");
    const auto input_file = (dir / "contacts.txt").u8string();
    const auto out_dir = (dir / "buckets").u8string();

    const std::size_t generated = lab2::DatasetGenerator::generate_contacts_file(input_file, 2500, 123);
    CHECK(generated == 2500);

    lab2::PipelineRunOptions opts;
    opts.input_path = input_file;
    opts.output_dir = out_dir;
    opts.key = lab2::IndexKey::Surname;
    opts.threads = 4;
    opts.chunk_size = 150;
    opts.queue_capacity = 4;
    opts.ordered_results = true;

    const auto res = lab2::execute_contacts_pipeline(opts);
    CHECK(res.stats.tasks_produced == 17);
    CHECK(res.stats.tasks_succeeded == 17);
    CHECK(res.stats.tasks_failed == 0);
    CHECK(res.index.total_contacts() == 2500);
    CHECK(res.invalid_lines == 0);
    CHECK(res.write_report.records_written == 2500);
    CHECK(res.write_report.files_written == res.index.bucket_count());
    CHECK(res.index.find_letter("\xD0\x90") != nullptr);
    CHECK(res.index.find_letter("\xD0\x91") != nullptr);

    const auto a_file = std::filesystem::u8path(out_dir) / std::filesystem::u8path("\xD0\x90.txt");
    CHECK(std::filesystem::exists(a_file));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

void test_bom_crlf_and_mixed_invalid_lines() {
    const auto dir = make_temp_dir("bom");
    const auto input_file = dir / "bom_contacts.txt";
    const auto out_dir = (dir / "out").u8string();

    {
        std::ofstream f(input_file, std::ios::binary);
        f << "\xEF\xBB\xBF"
          << "{\xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2; \xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD; \xD0\x98\xD0\xB2\xD0\xB0\xD0\xBD\xD0\xBE\xD0\xB2\xD0\xB8\xD1\x87; +7001}\r\n"
          << "\r\n"
          << "corrupted_row\r\n"
          << "{apple; Adam; A; +7002}\n"
          << "{Egorov; Egor; Egorovich; +7003}\n";
    }

    lab2::PipelineRunOptions opts;
    opts.input_path = input_file.u8string();
    opts.output_dir = out_dir;
    opts.key = lab2::IndexKey::Name;
    opts.threads = 2;
    opts.chunk_size = 2;
    opts.queue_capacity = 2;

    const auto res = lab2::execute_contacts_pipeline(opts);
    CHECK(res.index.total_contacts() == 3);
    CHECK(res.invalid_lines == 1);
    CHECK(res.index.find_letter("A") != nullptr && res.index.find_letter("A")->size() == 1);
    CHECK(res.index.find_letter("E") != nullptr && res.index.find_letter("E")->size() == 1);
    CHECK(res.index.find_letter("\xD0\xB8") != nullptr && res.index.find_letter("\xD0\xB8")->size() == 1);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

void test_empty_input_file() {
    const auto dir = make_temp_dir("empty");
    const auto input_file = dir / "empty.txt";
    const auto out_dir = (dir / "out").u8string();
    {
        std::ofstream f(input_file, std::ios::binary);
    }

    lab2::PipelineRunOptions opts;
    opts.input_path = input_file.u8string();
    opts.output_dir = out_dir;
    opts.threads = 3;
    opts.chunk_size = 100;

    const auto res = lab2::execute_contacts_pipeline(opts);
    CHECK(res.stats.tasks_produced == 0);
    CHECK(res.index.total_contacts() == 0);
    CHECK(res.write_report.files_written == 0);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

void test_missing_input_file_throws() {
    lab2::PipelineRunOptions opts;
    opts.input_path = (std::filesystem::temp_directory_path() / "acos_nonexistent_dir_xyz" / "no_such_contacts.txt").u8string();
    bool threw = false;
    try {
        lab2::execute_contacts_pipeline(opts);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

void test_safe_filenames_and_invalid_options() {
    CHECK(lab2::IndexFileWriter::safe_letter_filename("#") == "_other.txt");
    CHECK(lab2::IndexFileWriter::safe_letter_filename("") == "_other.txt");
    CHECK(lab2::IndexFileWriter::safe_letter_filename(" ") == "_code_20.txt");
    CHECK(lab2::IndexFileWriter::safe_letter_filename("\x7F") == "_code_7f.txt");
    CHECK(lab2::IndexFileWriter::safe_letter_filename("*") == "_code_2a.txt");
    CHECK(lab2::IndexFileWriter::safe_letter_filename("/") == "_code_2f.txt");
    CHECK(lab2::IndexFileWriter::safe_letter_filename("\xD0\x94") == "\xD0\x94.txt");

    lab2::ContactIndex empty_idx;
    bool threw_writer = false;
    try {
        lab2::IndexFileWriter::write_buckets("", empty_idx);
    } catch (const std::invalid_argument&) {
        threw_writer = true;
    }
    CHECK(threw_writer);

    bool threw_gen = false;
    try {
        lab2::DatasetGenerator::generate_contacts_file("", 10);
    } catch (const std::invalid_argument&) {
        threw_gen = true;
    }
    CHECK(threw_gen);

    lab2::PipelineRunOptions bad_chunk;
    bad_chunk.input_path = "contacts.txt";
    bad_chunk.chunk_size = 0;
    bool threw_chunk = false;
    try {
        lab2::execute_contacts_pipeline(bad_chunk);
    } catch (const std::invalid_argument&) {
        threw_chunk = true;
    }
    CHECK(threw_chunk);

    lab2::PipelineRunOptions bad_out;
    bad_out.input_path = "contacts.txt";
    bad_out.output_dir.clear();
    bad_out.write_output = true;
    bool threw_out = false;
    try {
        lab2::execute_contacts_pipeline(bad_out);
    } catch (const std::invalid_argument&) {
        threw_out = true;
    }
    CHECK(threw_out);

    lab2::PipelineRunOptions bad_empty_in;
    bad_empty_in.input_path.clear();
    bool threw_empty_in = false;
    try {
        lab2::execute_contacts_pipeline(bad_empty_in);
    } catch (const std::invalid_argument&) {
        threw_empty_in = true;
    }
    CHECK(threw_empty_in);

    const auto dir_input = make_temp_dir("dir_input");
    lab2::PipelineRunOptions dir_opts;
    dir_opts.input_path = dir_input.u8string();
    bool threw_dir = false;
    try {
        lab2::execute_contacts_pipeline(dir_opts);
    } catch (const std::runtime_error&) {
        threw_dir = true;
    }
    CHECK(threw_dir);

    const auto zero_file = (dir_input / "zero.txt").u8string();
    CHECK(lab2::DatasetGenerator::generate_contacts_file(zero_file, 0) == 0);
    lab2::ChunkedFileReader reader(zero_file);
    CHECK(reader.is_open());
    std::vector<std::string> chunk;
    CHECK(!reader.read_chunk(0, chunk));
    CHECK(!reader.read_chunk(10, chunk));

    std::error_code ec;
    std::filesystem::remove_all(dir_input, ec);
}

}

int main() {
    test_end_to_end_generated_dataset();
    test_bom_crlf_and_mixed_invalid_lines();
    test_empty_input_file();
    test_missing_input_file_throws();
    test_safe_filenames_and_invalid_options();
    std::cout << "test_integration: all tests passed\n";
    return 0;
}
