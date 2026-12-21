// R5b side of the R5c section-66 comparison: the shared PLAY benchmark compiled against the
// archived R5b sources (include path selects the revision).
#include "motive.hpp"
#include "motive_play_benchmark.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: motive-r5b-benchmark OUTPUT_CSV\n";
        return 2;
    }
    std::ofstream out(argv[1]);
    if (!out) {
        std::cerr << "Cannot open " << argv[1] << '\n';
        return 1;
    }
    out << std::fixed << std::setprecision(3);
    motive_benchmark::header(out);
    motive_benchmark::run(out, "R5b");
    std::cout << "R5b benchmark written to " << argv[1] << '\n';
    return out ? 0 : 1;
}
