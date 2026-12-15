#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pulse {
using Number = std::uint64_t;
struct Ticks { Number idle, kernel, user; };

inline std::optional<int> utilization(Ticks prev, Ticks now) {
    if (now.idle < prev.idle || now.kernel < prev.kernel || now.user < prev.user)
        return {};
    // Windows counts idle ticks as part of kernel time.
    auto total = (now.kernel - prev.kernel) + (now.user - prev.user);
    auto idle = now.idle - prev.idle;
    if (!total || idle > total) return {};
    return int(100.0 * double(total - idle) / double(total) + 0.5);
}

inline std::vector<std::wstring> lines(const std::wstring& data) {
    std::vector<std::wstring> result;
    std::wstring line;
    auto finish = [&] {
        if (!line.empty()) result.push_back(line);
        line.clear();
    };
    for (auto c : data) {
        if (c == L'\r' || c == L'\n') finish();
        else if (c && c != 0xfeff) line += c;
    }
    finish();
    return result;
}

struct Distribution { std::wstring name; bool running; };

inline std::vector<Distribution> combine(const std::vector<std::wstring>& installed,
                                          const std::vector<std::wstring>& live) {
    std::vector<Distribution> result;
    for (const auto& name : installed)
        result.push_back({name, std::find(live.begin(), live.end(), name) != live.end()});
    // A distribution may have been imported between queries.
    for (const auto& name : live)
        if (std::find(installed.begin(), installed.end(), name) == installed.end())
            result.push_back({name, true});
    std::stable_partition(result.begin(), result.end(), [](const auto& d){ return d.running; });
    return result;
}

enum class Advice { Normal, Cpu, Memory, Both, Unknown };

class Pressure {
    int cpu = 0, ram = 0;
    static int step(int count, int value, int high) {
        if (value >= high) return std::min(count + 1, 5);
        if (value < high - 5) return 0;
        return count == 5 ? count : 0;
    }
public:
    Advice update(int usage, int memory) {
        cpu = step(cpu, usage, 90);
        ram = step(ram, memory, 88);
        if (cpu == 5 && ram == 5) return Advice::Both;
        if (ram == 5) return Advice::Memory;
        if (cpu == 5) return Advice::Cpu;
        if (usage < 0 || memory < 0) return Advice::Unknown;
        return Advice::Normal;
    }
};
}
