#pragma once

#include "einstein/simulation.h"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <initializer_list>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

namespace einstein::training_cli {

using Options = std::map<std::string, std::string>;

inline Options parseOptions(int argc, char** argv, std::initializer_list<std::string_view> required) {
    Options options;

    for (int i = 1; i < argc; i += 2) {
        const std::string key = argv[i];
        if (std::find(required.begin(), required.end(), key) == required.end()) {
            throw std::runtime_error("Unknown option: " + key);
        }
        if (i + 1 >= argc) {
            throw std::runtime_error("Missing value for " + key);
        }
        const std::string value = argv[i + 1];
        if (value.empty() || value.rfind("--", 0) == 0) {
            throw std::runtime_error("Missing value for " + key);
        }
        if (!options.emplace(key, value).second) {
            throw std::runtime_error("Duplicate option: " + key);
        }
    }
    for (const auto key : required) {
        if (options.find(std::string(key)) == options.end()) {
            throw std::runtime_error("Missing required option: " + std::string(key));
        }
    }
    return options;
}

inline std::size_t parseGameCount(const std::string& text) {
    std::size_t count{};
    const char* first = text.data();
    const char* last = first + text.size();
    const auto [end, error] = std::from_chars(first, last, count);

    if (error != std::errc{} || end != last || count == 0 || count % 2 != 0) {
        throw std::runtime_error("Expected a positive even game count, got: " + text);
    }
    return count;
}

template <typename T>
T valueOrThrow(std::variant<T, std::string> result) {
    if (const auto* error = std::get_if<std::string>(&result)) {
        throw std::runtime_error(*error);
    }
    return std::get<T>(std::move(result));
}

inline void prepareOutput(const std::filesystem::path& path) {
    const auto parent = path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }
}

inline void printSideStats(std::string_view name, const SideStats& stats) {
    std::cout << name << " decisions=" << stats.decisions
              << ", latency (ms): mean=" << stats.meanMs
              << ", P50=" << stats.p50Ms << ", P95=" << stats.p95Ms
              << ", P99=" << stats.p99Ms << ", max=" << stats.maxMs << '\n';

    if (stats.hardDecisions > 0) {
        std::cout << name << " Hard decisions=" << stats.hardDecisions
                  << ", nodes=" << stats.totalNodes
                  << ", budget exhausted=" << stats.exhaustedCount;
        if (stats.meanDepth) std::cout << ", mean depth=" << *stats.meanDepth;
        if (stats.minDepth) std::cout << ", min depth=" << *stats.minDepth;
        std::cout << '\n';
    }
}

inline void printSummary(std::string_view label, const MatchReport& report) {
    std::cout << label << ": pairs=" << report.pairs.size()
              << ", games=" << 2 * report.pairs.size()
              << ", mean plies=" << report.meanPlies << '\n'
              << "Candidate win rate=" << 100 * report.winRate << "%"
              << ", as Red=" << 100 * report.winRateAsRed << "%"
              << ", as Blue=" << 100 * report.winRateAsBlue << "%\n";

    std::cout << "SE=";
    if (report.standardError) std::cout << 100 * *report.standardError << " pp";
    else std::cout << "NA";
    std::cout << ", 95% CI=";
    if (report.ciLow && report.ciHigh) {
        std::cout << '[' << 100 * *report.ciLow << "%, " << 100 * *report.ciHigh << "%]";
    } else {
        std::cout << "NA";
    }
    std::cout << '\n';

    printSideStats("candidate", report.candidateStats);
    printSideStats("opponent", report.opponentStats);
}

}  // namespace einstein::training_cli
