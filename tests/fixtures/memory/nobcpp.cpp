// Test project for --max-ram: six commands that need 80 MB each and write down when they
// start and end, so the test can tell how many ran at the same time.
#include "../../nobcpp.hpp"

int main(int argc, char** argv)
{
    nob::rebuild_self(__FILE__, argc, argv, {"../../nobcpp.hpp"});

    nob::Build b(argc, argv);
    b.flags.std = 20;
    auto hog = b.executable("hog", "tools");
    auto work = b.custom("work");
    for (int i = 0; i < 6; ++i)
    {
        const auto out = b.output_dir() / ("out" + std::to_string(i));
        work->add_command(hog, {"80", out.string()}, {}, {out});
    }
    return b.run();
}
