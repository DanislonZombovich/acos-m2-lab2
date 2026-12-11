#include "io/stream_io.hpp"

#include "core/trace_logger.hpp"
#include "domain/contact_task.hpp"
#include "domain/utf8_utils.hpp"

#include <array>
#include <memory>
#include <random>
#include <stdexcept>
#include <utility>

namespace lab2 {

std::filesystem::path path_from_utf8(const std::string& utf8_path) {
    return std::filesystem::u8path(utf8_path);
}

ChunkedFileReader::ChunkedFileReader(const std::string& path) {
    if (path.empty()) {
        return;
    }
    const std::filesystem::path file_path = path_from_utf8(path);
    std::error_code ec;
    if (std::filesystem::is_directory(file_path, ec)) {
        return;
    }
    stream_.open(file_path, std::ios::binary);
}

bool ChunkedFileReader::read_chunk(std::size_t max_lines, std::vector<std::string>& out_lines) {
    out_lines.clear();
    if (!stream_.is_open() || max_lines == 0) {
        return false;
    }

    std::string line;
    while (out_lines.size() < max_lines && std::getline(stream_, line)) {
        if (first_line_) {
            first_line_ = false;
            if (line.size() >= 3 &&
                static_cast<unsigned char>(line[0]) == 0xEFu &&
                static_cast<unsigned char>(line[1]) == 0xBBu &&
                static_cast<unsigned char>(line[2]) == 0xBFu) {
                line.erase(0, 3);
            }
        }
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!trim_ascii_whitespace(line).empty()) {
            out_lines.push_back(std::move(line));
        }
    }
    if (stream_.bad()) {
        throw std::runtime_error("failed while reading input file");
    }
    return !out_lines.empty();
}

std::string IndexFileWriter::safe_letter_filename(const std::string& key) {
    if (key.empty() || key == "#") {
        return "_other.txt";
    }
    for (unsigned char ch : key) {
        if (ch <= 0x20u || ch == 0x7Fu || ch == '/' || ch == '\\' || ch == ':' || ch == '*' ||
            ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') {
            static constexpr char kHex[] = "0123456789abcdef";
            std::string out = "_code";
            for (unsigned char b : key) {
                out.push_back('_');
                out.push_back(kHex[(b >> 4) & 0x0Fu]);
                out.push_back(kHex[b & 0x0Fu]);
            }
            out += ".txt";
            return out;
        }
    }
    return key + ".txt";
}

WriteReport IndexFileWriter::write_buckets(const std::string& output_dir, const ContactIndex& index) {
    if (output_dir.empty()) {
        throw std::invalid_argument("output directory must not be empty");
    }
    const std::filesystem::path dir_path = path_from_utf8(output_dir);
    std::filesystem::create_directories(dir_path);

    WriteReport report;
    const auto keys = index.sorted_keys();
    for (const auto& key : keys) {
        const auto it = index.buckets().find(key);
        if (it == index.buckets().end()) {
            continue;
        }
        const std::filesystem::path file_path = dir_path / path_from_utf8(safe_letter_filename(key));
        std::ofstream out(file_path, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            throw std::runtime_error("failed to open output file: " + file_path.u8string());
        }
        for (const auto& contact : it->second) {
            out << contact.format() << '\n';
            ++report.records_written;
        }
        out.flush();
        if (!out) {
            throw std::runtime_error("failed while writing output file: " + file_path.u8string());
        }
        ++report.files_written;
    }
    return report;
}

std::size_t DatasetGenerator::generate_contacts_file(const std::string& path,
                                                     std::size_t count,
                                                     std::uint64_t seed) {
    if (path.empty()) {
        throw std::invalid_argument("output path must not be empty");
    }
    const std::filesystem::path file_path = path_from_utf8(path);
    if (file_path.has_parent_path()) {
        std::filesystem::create_directories(file_path.parent_path());
    }

    std::ofstream out(file_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        throw std::runtime_error("failed to open file for generation: " + path);
    }

    static constexpr std::array<const char*, 33> kSurnames = {
        "Абрамов", "Борисов", "Волков", "Глазов", "Данилов", "Егоров",
        "Ёлкин", "Жулин", "Зайцев", "Иванов", "Йохансон", "Козлов",
        "Лебедев", "Морозов", "Новиков", "Орлов", "Петров", "Романов",
        "Соколов", "Тихонов", "Ульянов", "Фёдоров", "Харитонов", "Цветков",
        "Чернов", "Шаров", "Щукин", "Ъухнов", "Ырысов", "Ьуров",
        "Эрнестов", "Юдин", "Яковлев"
    };

    static constexpr std::array<const char*, 16> kNames = {
        "Александр", "Борис", "Владимир", "Григорий", "Даниил", "Егор",
        "Иван", "Кирилл", "Максим", "Николай", "Олег", "Павел",
        "Роман", "Сергей", "Тимофей", "Фёдор"
    };

    static constexpr std::array<const char*, 12> kPatronymics = {
        "Александрович", "Алексеевич", "Андреевич", "Борисович",
        "Викторович", "Дмитриевич", "Евгеньевич", "Иванович",
        "Максимович", "Николаевич", "Олегович", "Сергеевич"
    };

    std::mt19937_64 rng(seed);
    std::uniform_int_distribution<std::size_t> surname_dist(0, kSurnames.size() - 1);
    std::uniform_int_distribution<std::size_t> name_dist(0, kNames.size() - 1);
    std::uniform_int_distribution<std::size_t> pat_dist(0, kPatronymics.size() - 1);
    std::uniform_int_distribution<int> phone_mid(100, 999);
    std::uniform_int_distribution<int> phone_tail(10, 99);

    for (std::size_t i = 0; i < count; ++i) {
        const char* surname = kSurnames[i < kSurnames.size() ? i : surname_dist(rng)];
        const char* name = kNames[name_dist(rng)];
        const char* patronymic = kPatronymics[pat_dist(rng)];
        out << '{' << surname << "; " << name << "; " << patronymic << "; +7-9"
            << (i % 90 + 10) << '-'
            << phone_mid(rng) << '-'
            << phone_tail(rng) << '-'
            << phone_tail(rng) << "}\n";
    }

    out.flush();
    if (!out) {
        throw std::runtime_error("failed while writing generated dataset: " + path);
    }
    return count;
}

PipelineRunResult execute_contacts_pipeline(const PipelineRunOptions& options) {
    if (options.input_path.empty()) {
        throw std::invalid_argument("input path must not be empty");
    }
    if (options.chunk_size == 0) {
        throw std::invalid_argument("chunk_size must be > 0");
    }
    if (options.write_output && options.output_dir.empty()) {
        throw std::invalid_argument("output directory must not be empty");
    }

    TraceLogger logger(options.trace);
    PipelineConfig cfg;
    cfg.consumer_count = options.threads == 0 ? 1 : options.threads;
    cfg.queue_capacity = options.queue_capacity;
    cfg.ordered_results = options.ordered_results;
    cfg.trace = options.trace;

    Pipeline pipeline(cfg, &logger);
    PipelineRunResult result;

    result.stats = pipeline.run(
        [&](TaskSubmitter& submitter) {
            ChunkedFileReader reader(options.input_path);
            if (!reader.is_open()) {
                throw std::runtime_error("cannot open input file: " + options.input_path);
            }
            std::uint64_t chunk_id = 0;
            std::vector<std::string> lines;
            while (reader.read_chunk(options.chunk_size, lines)) {
                auto task = std::make_unique<ContactChunkTask>(
                    chunk_id++,
                    std::move(lines),
                    options.key,
                    options.simulated_delay_ms,
                    &logger);
                if (!submitter.submit(std::move(task))) {
                    break;
                }
                lines.clear();
            }
        },
        [&](TaskOutcome& outcome) {
            if (!outcome.success || !outcome.task) {
                return;
            }
            auto* chunk_task = dynamic_cast<ContactChunkTask*>(outcome.task.get());
            if (!chunk_task) {
                return;
            }
            result.invalid_lines += chunk_task->invalid_count();
            result.index.merge(std::move(chunk_task->local_index()));
        });

    if (result.stats.producer_failed) {
        throw std::runtime_error(result.stats.producer_error);
    }

    if (options.write_output) {
        result.write_report = IndexFileWriter::write_buckets(options.output_dir, result.index);
    }

    return result;
}

}
