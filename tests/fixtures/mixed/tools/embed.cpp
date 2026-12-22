#include "quote.hpp"
#include <fstream>

int main(int argc, char** argv)
{
    std::ifstream in(argv[argc - 2]);
    std::string line;
    std::getline(in, line);
    std::ofstream(argv[argc - 1]) << quote(line) << "\n";
}
