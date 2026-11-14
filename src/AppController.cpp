#include "AppController.hpp"

#include <iostream>
#include <string_view>

namespace risktree {

int AppController::run(int argc, char* argv[]) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "RiskTree - What-if Portfolio Risk Analyzer\n"
                     "Usage: risktree [--help|--demo|--benchmark]\n"
                     "Architecture scaffold only. Analysis and FTXUI are not implemented.\n";
        return 0;
    }
    if (argc == 1 || (argc == 2 &&
        (std::string_view(argv[1]) == "--demo" ||
         std::string_view(argv[1]) == "--benchmark"))) {
        std::cerr << "Requested mode is not implemented in this scaffold.\n";
        return 2;
    }
    std::cerr << "Invalid arguments. Use --help.\n";
    return 1;
}

} // namespace risktree