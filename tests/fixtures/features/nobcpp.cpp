// Test project for the features ASTra needed: build script options, try_compile, a
// second language with header tracking, an object made by a command inside a library,
// a subproject via scope(), and a library and an executable with the same name.
#include "../../nobcpp.hpp"
#include "sub/sub_build.hpp"

int main(int argc, char** argv)
{
    nob::rebuild_self(__FILE__, argc, argv, {"../../nobcpp.hpp", "sub/sub_build.hpp"});

    nob::Build b(argc, argv);
    b.flags.std = 20;
    const std::string mode = b.option("mode", "plain", "how the app greets");
    bool openmp = b.flag("openmp", false, "use OpenMP if the compiler supports it");
    if (openmp && !b.try_compile("#include <omp.h>\nint main() { return omp_get_max_threads() > 0 ? 0 : 1; }",
                                 {"-fopenmp"}))
    {
        openmp = false;
    }
    // stands in for hipcc / nvcc: another compiler for another extension
    b.add_language({.extensions = {".kern"}, .compiler = {"c++", "-x", "c++"}});

    auto sub = add_sub(b.scope("sub"));

    auto lib = b.static_lib("feat", "src/lib");
    lib->add_sources("kernels");
    // an object made by a command becomes part of the archive
    const auto gpu_obj = b.output_dir() / "gpu.o";
    lib->add_command({"c++", "-c", "gpu/stub.cpp", "-o", gpu_obj.string()}, {"gpu/stub.cpp", "gpu/value.hpp"},
                     {gpu_obj});
    lib->add_object(gpu_obj);
    lib->link(sub);
    lib->define("MODE=\"" + mode + "\"", /*public=*/true);
    if (openmp)
    {
        // twice on purpose: duplicates are removed
        lib->public_flags.compile_flags.push_back("-fopenmp");
        lib->flags.compile_flags.push_back("-fopenmp");
    }

    auto app = b.executable("feat", "src/app"); // same name as the library
    app->link(lib);
    if (b.flag("pc", false, "also link the fake pkg-config package nobcpp-omp"))
    {
        app->link(b.pkg_config("nobcpp-omp"));
    }

    return b.run();
}
