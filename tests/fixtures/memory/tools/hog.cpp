#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

// hog <megabytes> <output>: uses that much memory for a moment
int main(int, char** argv)
{
    auto log = [](const char* event) {
        std::FILE* f = std::fopen("hog.log", "a");
        std::fputs(event, f);
        std::fclose(f);
    };
    log("+");
    const size_t size = std::strtoul(argv[1], nullptr, 10) << 20;
    char* memory = static_cast<char*>(std::malloc(size));
    std::memset(memory, 1, size);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    std::fclose(std::fopen(argv[2], "w"));
    log("-");
    return memory[size / 2] == 1 ? 0 : 1;
}
