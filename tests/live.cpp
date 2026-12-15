#include "../src/metrics.hpp"
#include <iostream>

int main() {
    using namespace pulse;
    Monitor m;
    Processes detail;
    m.read(&detail);
    Sleep(2000);
    auto s=m.read(&detail);
    auto apps=detail.ranked(true,true);
    if(apps.empty() || apps.front().cpu<0 || apps.front().cpu>101) return 1;
    auto i=inspect();
    // No distribution names or machine identifiers in console output.
    std::cout << "CPU " << s.cpu << "% RAM " << s.memory << "% Available MiB "
        << s.available/1048576 << " Vmmem MiB " << s.vm.value_or(0)/1048576
        << " network available " << bool(s.network)
        << " WSL known " << i.known << " installed " << i.entries.size()
        << " running " << i.count() << '\n';
    return s.cpu<0 || s.cpu>100 || !s.total || !i.known ? 1 : 0;
}
