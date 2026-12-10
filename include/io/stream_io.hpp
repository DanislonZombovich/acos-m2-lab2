#pragma once

#include "core/pipeline.hpp"
#include "domain/contact.hpp"
#include "domain/contact_index.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace lab2 {

std::filesystem::path path_from_utf8(const std::string& utf8_path);

class ChunkedFileReader {
public:
    explicit ChunkedFileReader(const std::string& path);

    bool is_open() const {
        return stream_.is_open();
    }

    bool read_chunk(std::size_t max_lines, std::vector<std::string>& out_lines);

private:
    std::ifstream stream_;
    bool first_line_ = true;
};

struct WriteReport {
    std::size_t files_written = 0;
    std::size_t records_written = 0;
};

class IndexFileWriter {
public:
    static std::string safe_letter_filename(const std::string& key);
    static WriteReport write_buckets(const std::string& output_dir, const ContactIndex& index);
};

class DatasetGenerator {
public:
    static std::size_t generate_contacts_file(const std::string& path,
                                              std::size_t count,
                                              std::uint64_t seed = 42);
};

struct PipelineRunOptions {
    std::string input_path;
    std::string output_dir = "output";
    IndexKey key = IndexKey::Surname;
    std::size_t threads = 4;
    std::size_t chunk_size = 2000;
    std::size_t queue_capacity = 32;
    std::size_t simulated_delay_ms = 0;
    bool ordered_results = false;
    bool trace = false;
    bool write_output = true;
};

struct PipelineRunResult {
    PipelineStats stats;
    ContactIndex index;
    WriteReport write_report;
    std::size_t invalid_lines = 0;
};

PipelineRunResult execute_contacts_pipeline(const PipelineRunOptions& options);

}
