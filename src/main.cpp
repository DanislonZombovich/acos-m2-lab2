#include "domain/contact.hpp"
#include "io/stream_io.hpp"

#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

#ifdef _WIN32
std::vector<std::string> get_utf8_args(int argc, char* argv[]) {
    int wargc = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (!wargv || wargc <= 0) {
        std::vector<std::string> fallback;
        fallback.reserve(static_cast<std::size_t>(argc));
        for (int i = 0; i < argc; ++i) {
            fallback.emplace_back(argv[i]);
        }
        return fallback;
    }
    std::vector<std::string> out;
    out.reserve(static_cast<std::size_t>(wargc));
    for (int i = 0; i < wargc; ++i) {
        const int needed = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
        if (needed > 1) {
            std::string s(static_cast<std::size_t>(needed - 1), '\0');
            WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, s.data(), needed, nullptr, nullptr);
            out.push_back(std::move(s));
        } else {
            out.emplace_back();
        }
    }
    LocalFree(wargv);
    return out;
}
#endif

void print_usage(const char* prog) {
    std::cout
        << "Usage: " << prog << " [options]\n\n"
        << "Options:\n"
        << "  --input <path>           Input file with contacts {Surname; Name; Patronymic; Phone}\n"
        << "  --output <dir>           Output directory for per-letter files (default: output)\n"
        << "  --key <field>            Index key: surname | name | patronymic (default: surname)\n"
        << "  --threads <n>            Number of consumer threads (default: hardware_concurrency)\n"
        << "  --chunk-size <n>         Lines per chunk (default: 2000)\n"
        << "  --queue-capacity <n>     Bounded BlockingQueue capacity, 0 = unbounded (default: 32)\n"
        << "  --ordered                Preserve chunk sequence order in ResultQueue\n"
        << "  --delay-ms <n>           Simulated processing delay per chunk in ms (default: 0)\n"
        << "  --trace                  Print synchronized Producer/Consumer trace logs\n"
        << "  --benchmark              Compare 1 consumer vs --threads consumers\n"
        << "  --query <letter>         Print indexed contacts starting with the given letter\n"
        << "  --generate <path>        Generate synthetic contacts file at <path>\n"
        << "  --generate-count <n>     Number of contacts to generate (default: 10000)\n"
        << "  --seed <n>               RNG seed for generator (default: 42)\n"
        << "  -h, --help               Show this help\n";
}

bool parse_size(std::string_view text, std::size_t& out) {
    if (text.empty()) {
        return false;
    }
    for (unsigned char ch : text) {
        if (ch < '0' || ch > '9') {
            return false;
        }
    }
    try {
        std::size_t pos = 0;
        const unsigned long long val = std::stoull(std::string(text), &pos, 10);
        if (pos != text.size() || val > static_cast<unsigned long long>(std::numeric_limits<std::size_t>::max())) {
            return false;
        }
        out = static_cast<std::size_t>(val);
        return true;
    } catch (...) {
        return false;
    }
}

void print_summary(const lab2::PipelineRunResult& res,
                   const lab2::PipelineRunOptions& opts) {
    std::cout << "=== Pipeline Summary ===\n"
              << "Key field:        " << lab2::index_key_name(opts.key) << '\n'
              << "Consumer threads: " << opts.threads << '\n'
              << "Queue capacity:   " << opts.queue_capacity << '\n'
              << "Chunk size:       " << opts.chunk_size << '\n'
              << "Chunks produced:  " << res.stats.tasks_produced << '\n'
              << "Chunks succeeded: " << res.stats.tasks_succeeded << '\n'
              << "Chunks failed:    " << res.stats.tasks_failed << '\n'
              << "Valid contacts:   " << res.index.total_contacts() << '\n'
              << "Invalid lines:    " << res.invalid_lines << '\n'
              << "Letter buckets:   " << res.index.bucket_count() << '\n'
              << "Files written:    " << res.write_report.files_written << " -> " << opts.output_dir << '\n'
              << "Elapsed time:     " << std::fixed << std::setprecision(2) << res.stats.elapsed_ms << " ms\n";

    std::cout << "Tasks per consumer:";
    for (std::size_t i = 0; i < res.stats.tasks_per_consumer.size(); ++i) {
        std::cout << " [#" << i << ": " << res.stats.tasks_per_consumer[i] << ']';
    }
    std::cout << '\n';
}

}

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    const std::vector<std::string> utf8_args = get_utf8_args(argc, argv);
#else
    std::vector<std::string> utf8_args;
    utf8_args.reserve(static_cast<std::size_t>(argc));
    for (int i = 0; i < argc; ++i) {
        utf8_args.emplace_back(argv[i]);
    }
#endif

    const char* prog_name = utf8_args.empty() ? "contacts_pipeline" : utf8_args[0].c_str();

    lab2::PipelineRunOptions opts;
    const unsigned int hw = std::thread::hardware_concurrency();
    opts.threads = hw == 0 ? 4 : static_cast<std::size_t>(hw);

    std::string generate_path;
    std::size_t generate_count = 10000;
    std::uint64_t seed = 42;
    std::string query_letter;
    bool benchmark = false;

    try {
        for (std::size_t i = 1; i < utf8_args.size(); ++i) {
            const std::string_view arg(utf8_args[i]);
            auto next_val = [&](std::string_view flag) -> std::string {
                if (i + 1 >= utf8_args.size()) {
                    throw std::invalid_argument("missing value for " + std::string(flag));
                }
                return utf8_args[++i];
            };

            if (arg == "-h" || arg == "--help") {
                print_usage(prog_name);
                return 0;
            }
            if (arg == "--input") {
                opts.input_path = next_val(arg);
            } else if (arg == "--output") {
                opts.output_dir = next_val(arg);
            } else if (arg == "--key") {
                const std::string val = next_val(arg);
                const auto parsed_key = lab2::parse_index_key(val);
                if (!parsed_key.has_value()) {
                    std::cerr << "Invalid --key: " << val << '\n';
                    return 1;
                }
                opts.key = *parsed_key;
            } else if (arg == "--threads") {
                if (!parse_size(next_val(arg), opts.threads) || opts.threads == 0) {
                    std::cerr << "Invalid --threads value\n";
                    return 1;
                }
            } else if (arg == "--chunk-size") {
                if (!parse_size(next_val(arg), opts.chunk_size) || opts.chunk_size == 0) {
                    std::cerr << "Invalid --chunk-size value\n";
                    return 1;
                }
            } else if (arg == "--queue-capacity") {
                if (!parse_size(next_val(arg), opts.queue_capacity)) {
                    std::cerr << "Invalid --queue-capacity value\n";
                    return 1;
                }
            } else if (arg == "--delay-ms") {
                if (!parse_size(next_val(arg), opts.simulated_delay_ms)) {
                    std::cerr << "Invalid --delay-ms value\n";
                    return 1;
                }
            } else if (arg == "--ordered") {
                opts.ordered_results = true;
            } else if (arg == "--trace") {
                opts.trace = true;
            } else if (arg == "--benchmark") {
                benchmark = true;
            } else if (arg == "--query") {
                query_letter = next_val(arg);
            } else if (arg == "--generate") {
                generate_path = next_val(arg);
            } else if (arg == "--generate-count") {
                if (!parse_size(next_val(arg), generate_count)) {
                    std::cerr << "Invalid --generate-count value\n";
                    return 1;
                }
            } else if (arg == "--seed") {
                std::size_t tmp_seed = 0;
                if (!parse_size(next_val(arg), tmp_seed)) {
                    std::cerr << "Invalid --seed value\n";
                    return 1;
                }
                seed = static_cast<std::uint64_t>(tmp_seed);
            } else {
                std::cerr << "Unknown argument: " << arg << '\n';
                print_usage(prog_name);
                return 1;
            }
        }

        if (!generate_path.empty()) {
            const std::size_t generated =
                lab2::DatasetGenerator::generate_contacts_file(generate_path, generate_count, seed);
            std::cout << "Generated " << generated << " contacts -> " << generate_path << '\n';
            if (opts.input_path.empty()) {
                return 0;
            }
        }

        if (opts.input_path.empty()) {
            print_usage(prog_name);
            return 1;
        }

        if (benchmark) {
            lab2::PipelineRunOptions seq_opts = opts;
            seq_opts.threads = 1;
            seq_opts.trace = false;
            seq_opts.write_output = false;
            const auto seq_res = lab2::execute_contacts_pipeline(seq_opts);

            const auto par_res = lab2::execute_contacts_pipeline(opts);
            print_summary(par_res, opts);

            const double speedup = par_res.stats.elapsed_ms > 0.0
                                       ? seq_res.stats.elapsed_ms / par_res.stats.elapsed_ms
                                       : 0.0;
            std::cout << "=== Benchmark (1 vs " << opts.threads << " consumers) ===\n"
                      << "Sequential (1 thread): " << std::fixed << std::setprecision(2)
                      << seq_res.stats.elapsed_ms << " ms\n"
                      << "Parallel (" << opts.threads << " threads): " << std::fixed << std::setprecision(2)
                      << par_res.stats.elapsed_ms << " ms\n"
                      << "Speedup: " << std::fixed << std::setprecision(2) << speedup << "x\n";

            if (!query_letter.empty()) {
                const auto* matches = par_res.index.find_letter(query_letter);
                std::cout << "=== Query [" << query_letter << "] ===\n";
                if (!matches) {
                    std::cout << "No contacts found.\n";
                } else {
                    std::cout << "Found " << matches->size() << " contacts:\n";
                    for (std::size_t idx = 0; idx < matches->size() && idx < 20; ++idx) {
                        std::cout << "  " << (*matches)[idx].format() << '\n';
                    }
                    if (matches->size() > 20) {
                        std::cout << "  ... (" << (matches->size() - 20) << " more)\n";
                    }
                }
            }
            return 0;
        }

        const auto res = lab2::execute_contacts_pipeline(opts);
        print_summary(res, opts);

        if (!query_letter.empty()) {
            const auto* matches = res.index.find_letter(query_letter);
            std::cout << "=== Query [" << query_letter << "] ===\n";
            if (!matches) {
                std::cout << "No contacts found.\n";
            } else {
                std::cout << "Found " << matches->size() << " contacts:\n";
                for (std::size_t idx = 0; idx < matches->size() && idx < 20; ++idx) {
                    std::cout << "  " << (*matches)[idx].format() << '\n';
                }
                if (matches->size() > 20) {
                    std::cout << "  ... (" << (matches->size() - 20) << " more)\n";
                }
            }
        }
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << '\n';
        return 1;
    }
}
