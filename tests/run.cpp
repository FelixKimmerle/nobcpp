// End to end tests: every example is copied to tests/tmp/examples/, bootstrapped and
// built from scratch, then the scenarios that broke in the past are replayed against it.
//
//     c++ -std=c++20 -o tests/run tests/run.cpp     (from the repository root)
//     ./tests/run [filter]
#include "../nobcpp.hpp"

namespace fs = std::filesystem;

struct Result
{
    int exit_code;
    std::string output;
};

class Tests
{
  public:
    explicit Tests(std::string filter) : filter_(std::move(filter))
    {
    }

    // Starts a test on a fresh copy of a project (examples/..., tests/fixtures/...).
    // Returns false if filtered out.
    bool begin(const std::string& name, const std::string& project)
    {
        name_ = name;
        if (!filter_.empty() && name.find(filter_) == std::string::npos)
        {
            return false;
        }
        // tests/tmp mirrors the repository layout, so the examples' include of
        // ../../nobcpp.hpp finds the copy at tests/tmp/nobcpp.hpp
        fs::path root = fs::absolute("tests/tmp");
        dir_ = root / "examples" / name;
        std::error_code ec;
        fs::remove_all(dir_, ec);
        fs::create_directories(dir_);
        fs::copy_file("nobcpp.hpp", root / "nobcpp.hpp", fs::copy_options::overwrite_existing);
        fs::copy(project, dir_, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        // drop build artifacts copied from a manual build of the example
        fs::remove_all(dir_ / "build", ec);
        fs::remove(dir_ / exe_name(), ec);

        auto cmd = nob::self_compile_command((dir_ / "nobcpp.cpp").string(), (dir_ / exe_name()).string());
        auto r = in_dir([&] { return nob::run_capture(cmd); });
        check(r.exit_code == 0, "bootstrap", r.output);
        return r.exit_code == 0;
    }

    Result nob(const std::vector<std::string>& args)
    {
        std::vector<std::string> cmd = {(dir_ / exe_name()).string(), "--no-color"};
        nob::append(cmd, args);
        auto r = in_dir([&] { return nob::run_capture(cmd); });
        return {r.exit_code, r.output};
    }

    void check(bool ok, const std::string& what, const std::string& output = "")
    {
        auto& c = nob::console();
        if (ok)
        {
            ++passed_;
            c.println(c.green("  ✓ ") + name_ + ": " + what);
            return;
        }
        ++failed_;
        c.println(c.red("  ✗ ") + name_ + ": " + what);
        if (!output.empty())
        {
            std::string indented;
            std::istringstream ss(output);
            std::string line;
            while (std::getline(ss, line))
            {
                indented += "      " + line + "\n";
            }
            c.print(c.dim(indented));
        }
    }

    void expect(const Result& r, int exit_code, const std::vector<std::string>& contains,
                const std::vector<std::string>& not_contains, const std::string& what)
    {
        bool ok = r.exit_code == exit_code;
        for (const auto& s : contains)
        {
            ok &= r.output.find(s) != std::string::npos;
        }
        for (const auto& s : not_contains)
        {
            ok &= r.output.find(s) == std::string::npos;
        }
        check(ok, what, ok ? "" : "exit code " + std::to_string(r.exit_code) + "\n" + r.output);
    }

    // Sets the modification time to now, i.e. newer than every build so far.
    void touch(const std::string& file)
    {
        fs::last_write_time(dir_ / file, fs::file_time_type::clock::now());
    }

    void write(const std::string& file, const std::string& content)
    {
        std::ofstream(dir_ / file, std::ios::trunc) << content;
        touch(file);
    }

    void replace(const std::string& file, const std::string& from, const std::string& to)
    {
        std::ifstream in(dir_ / file);
        std::stringstream ss;
        ss << in.rdbuf();
        in.close();
        std::string text = ss.str();
        size_t pos = text.find(from);
        if (pos == std::string::npos)
        {
            check(false, "replace '" + from + "' in " + file);
            return;
        }
        write(file, text.replace(pos, from.size(), to));
    }

    void remove(const std::string& file)
    {
        fs::remove(dir_ / file);
    }

    int summary()
    {
        auto& c = nob::console();
        c.println("\n" + (failed_ ? c.red("✗ ") : c.green("✓ ")) + std::to_string(passed_) + " passed, " +
                  std::to_string(failed_) + " failed");
        return failed_ ? 1 : 0;
    }

  private:
    std::string filter_;
    std::string name_;
    fs::path dir_;
    int passed_ = 0;

  public:
    const fs::path& dir() const
    {
        return dir_;
    }

    // Continues the current test in another directory (e.g. a copy of the project).
    void set_dir(const fs::path& dir)
    {
        dir_ = dir;
    }

  private:
    int failed_ = 0;

    static std::string exe_name()
    {
        return nob::target_windows ? "nobcpp.exe" : "nobcpp";
    }

    template <typename F> nob::ProcessResult in_dir(F f)
    {
        fs::path old = fs::current_path();
        fs::current_path(dir_);
        auto r = f();
        fs::current_path(old);
        return r;
    }
};

int main(int argc, char** argv)
{
    nob::rebuild_self(__FILE__, argc, argv, {"../nobcpp.hpp"});
    if (!fs::exists("examples"))
    {
        nob::console().error("run the tests from the repository root");
        return 2;
    }
    Tests t(argc > 1 ? argv[1] : "");

    if (t.begin("basic", "examples/01_basic"))
    {
        t.expect(t.nob({"run"}), 0, {"Hello, nobcpp!", "6 * 7 = 42"}, {}, "builds and runs");
        t.expect(t.nob({}), 0, {"everything up to date"}, {}, "second build does nothing");
        // colors are on in a terminal: compiler color flags must not reach `ar`
        t.expect(t.nob({"rebuild", "--color=always"}), 0, {"built 5/5"}, {}, "colored build (as in a terminal) works");

        t.touch("src/greeter/greeter.hpp");
        t.expect(t.nob({}), 0, {"src/greeter/greeter.cpp", "src/app/main.cpp", "built 4/5"}, {"format.cpp"},
                 "touching a header rebuilds exactly its includers");

        t.expect(t.nob({"release"}), 0, {"release: built 5/5"}, {},
                 "switching profiles builds into a separate directory");
        t.expect(t.nob({}), 0, {"debug: everything up to date"}, {}, "switching back reuses the debug build");

        // used to crash with an uncaught filesystem_error on every following build
        t.remove("src/app/util/format.hpp");
        t.expect(t.nob({}), 1, {"build failed", "format.hpp"}, {"filesystem_error"},
                 "a deleted header gives a compiler error, not a crash");
        t.write("src/app/util/format.hpp",
                "#pragma once\n#include <string>\nstd::string format_product(int a, int b);\n");
        t.expect(t.nob({}), 0, {"debug: built"}, {}, "restoring the header recovers");

        t.write("src/greeter/greeter.cpp", "#include \"greeter.hpp\"\nstd::string greet(\n");
        t.write("src/app/util/format.cpp", "int broken = ;\n");
        t.expect(t.nob({}), 1, {"2 errors", "✗ src/app/util/format.cpp", "✗ src/greeter/greeter.cpp"}, {},
                 "errors of all files are reported");

        t.expect(t.nob({"relase"}), 2, {"unknown command, profile or target 'relase'"}, {}, "typos are rejected");

        t.touch("nobcpp.cpp");
        t.expect(t.nob({"help"}), 0, {"rebuilding", "usage:"}, {}, "the build script rebuilds itself");
        t.replace("nobcpp.cpp", "b.flags.std = 20;", "b.flags.std = 20 +;");
        t.expect(t.nob({}), 1, {"rebuilding the build script failed"}, {},
                 "a broken build script fails with exit code 1");
        t.replace("nobcpp.cpp", "b.flags.std = 20 +;", "b.flags.std = 20;");
        t.expect(t.nob({"help"}), 0, {"usage:"}, {}, "and recovers once fixed");
    }

    if (t.begin("commands", "examples/01_basic"))
    {
        t.replace("nobcpp.cpp", "    return b.run();",
                  "    auto assets = b.custom(\"assets\");\n"
                  "    assets->add_copy(\"src/greeter\", b.output_dir() / \"assets\");\n"
                  "    assets->add_command({\"cmake\", \"-E\", \"copy\", \"src/app/main.cpp\",\n"
                  "                         (b.output_dir() / \"main.copy\").string()},\n"
                  "                        {\"src/app/main.cpp\"}, {b.output_dir() / \"main.copy\"});\n"
                  "    app->link(assets);\n"
                  "    greeter->flags.opt = nob::Opt::O2;\n"
                  "    return b.run();");
        t.expect(t.nob({"-v", "run"}), 0, {"Hello, nobcpp!", "-O2 -g -Wall", "-O0 -g -Wall"}, {},
                 "target flags override the profile (-O2 for greeter, -O0 elsewhere)");
        bool copied = fs::exists(t.dir() / "build/debug/assets/greeter.hpp") &&
                      fs::exists(t.dir() / "build/debug/assets/greeter.cpp") &&
                      fs::exists(t.dir() / "build/debug/main.copy");
        t.check(copied, "copies and commands produce their outputs");
        t.expect(t.nob({}), 0, {"everything up to date"}, {}, "and are not rerun");
        t.touch("src/greeter/greeter.hpp");
        t.expect(t.nob({}), 0, {"src/greeter/greeter.hpp", "src/greeter/greeter.cpp"}, {"main.copy"},
                 "a changed input reruns only its copy");
        t.touch("src/app/main.cpp");
        t.expect(t.nob({}), 0, {"src/app/main.cpp", "built 3/"}, {}, "a command reruns without forcing extra relinks");
    }

    if (t.begin("timing", "examples/01_basic"))
    {
        t.expect(t.nob({}), 0, {"built 5/5"}, {}, "first build records the job times");
        t.expect(t.nob({"clean"}), 0, {"removed build/debug"}, {}, "clean");
        t.expect(t.nob({"stats"}), 0, {"src/app/main.cpp", "sum of job times"}, {"no timing data", "no recorded time"},
                 "the timing history survives 'clean'");
        t.expect(t.nob({"rebuild"}), 0, {"built 5/5"}, {}, "and 'rebuild' builds everything");

        t.write("src/app/main.cpp", "int main() { return undefined_thing; }\n");
        t.expect(t.nob({}), 1, {"build failed"}, {}, "a failing compile");
        t.expect(t.nob({"stats"}), 0, {"src/app/main.cpp", "sum of job times"}, {"no recorded time"},
                 "keeps the last successful time of the file");
        t.write("src/app/main.cpp", "#include \"greeter.hpp\"\n#include <iostream>\n"
                                    "int main() { std::cout << greet(\"again\") << \"\\n\"; }\n");

        t.write("src/extra.cpp", "int extra() { return 1; }\n");
        t.replace("nobcpp.cpp", "    app->link(greeter);",
                  "    app->link(greeter);\n    app->add_source(\"src/extra.cpp\");");
        t.expect(t.nob({"stats"}), 0,
                 {"1 jobs have no recorded time yet and are estimated from their file size (extra.cpp)"}, {},
                 "a new file is estimated from its size, the other objects keep their place and time");

        t.expect(t.nob({}), 0, {"src/extra.cpp"}, {}, "the new file is built");
        t.replace("nobcpp.cpp", "\n    app->add_source(\"src/extra.cpp\");", "");
        t.expect(t.nob({}), 0, {"debug: built"}, {}, "and removed from the build again");
        t.check(fs::exists(t.dir() / "build/debug/obj/app/src/extra.cpp.o"),
                "a source only left out of the build keeps its object (conditional targets come back)");
        t.replace("nobcpp.cpp", "    app->link(greeter);",
                  "    app->link(greeter);\n    app->add_source(\"src/extra.cpp\");");
        t.expect(t.nob({}), 0, {"build/debug/app"}, {"src/extra.cpp"}, "and is not recompiled when it comes back");
        t.replace("nobcpp.cpp", "\n    app->add_source(\"src/extra.cpp\");", "");
        fs::remove(t.dir() / "src/extra.cpp");
        t.expect(t.nob({}), 0, {"debug: built"}, {}, "a deleted source");
        t.check(!fs::exists(t.dir() / "build/debug/obj/app/src/extra.cpp.o") &&
                    fs::exists(t.dir() / "build/debug/obj/app/src/app/main.cpp.o"),
                "the object of a deleted source is deleted, the others stay");
        t.expect(t.nob({"cleanall"}), 0, {"removed build"}, {}, "cleanall");
        t.expect(t.nob({"stats"}), 0, {"no timing data"}, {}, "removes the history too");
    }

    if (t.begin("copied", "examples/01_basic"))
    {
        // the bootstrap compiles with an absolute path, like a self-rebuild does, so
        // __FILE__ in the binary points at this directory
        t.expect(t.nob({}), 0, {"built 5/5"}, {}, "original builds");
        fs::path original = t.dir();
        fs::path copy = original.parent_path() / "copied_moved";
        std::error_code ec;
        fs::remove_all(copy, ec);
        fs::copy(original, copy, fs::copy_options::recursive);
        t.set_dir(copy);
        t.replace("nobcpp.cpp", "    return b.run();", "    // edited in the copy\n    return b.run();");
        t.expect(t.nob({"help"}), 0, {"rebuilding", "usage:"}, {},
                 "a copied checkout rebuilds when its own build script changes");
        t.set_dir(original);
        t.expect(t.nob({}), 0, {"everything up to date"}, {"rebuilding"}, "and the original is not affected");
    }

    if (t.begin("features", "tests/fixtures/features"))
    {
        t.expect(t.nob({"run", "feat"}), 0, {"mode=plain kern=6 gpu=1 sub=42 openmp=no"}, {},
                 "options, second language, object from a command, subproject");
        t.check(fs::exists(t.dir() / "build/debug/libfeat.a") && fs::exists(t.dir() / "build/debug/feat") &&
                    fs::exists(t.dir() / "build/debug/obj/feat.lib") &&
                    fs::exists(t.dir() / "build/debug/obj/feat.exe"),
                "a library and an executable can share a name");

        // the bug that cost ASTra a benchmark: only the command's object changes
        t.write("gpu/value.hpp", "#pragma once\n#define GPU_VALUE 2\n");
        t.expect(t.nob({"run", "feat"}), 0, {"gpu=2"}, {"gpu=1"},
                 "a changed object from a command is archived and relinked");
        t.write("kernels/kern.hpp", "#pragma once\n#define KERN_FACTOR 5\n");
        t.expect(t.nob({"run", "feat"}), 0, {"kernels/scale.kern", "kern=10"}, {},
                 "headers of a second language's files are tracked");
        t.expect(t.nob({}), 0, {"everything up to date"}, {}, "and nothing is rebuilt afterwards");

        t.expect(t.nob({"--mode", "fancy", "run", "feat"}), 0, {"mode=fancy"}, {}, "--name value");
        t.expect(t.nob({"run", "feat", "--mode=loud"}), 0, {"mode=loud"}, {}, "--name=value, anywhere");
        t.expect(t.nob({"--moed=x"}), 2, {"unknown option '--moed'", "listed by help"}, {},
                 "unknown options are errors");
        t.expect(t.nob({"--moed", "fancy"}), 2, {"unknown option '--moed'"}, {"unknown command"},
                 "also with a separate value");
        {
            using V = std::vector<std::string>;
            V linker = {"c++",          "a.o", "-z",       "relro",    "-z",       "now",   "-Wl,-rpath,x",
                        "-Wl,-rpath,x", "-lm", "-lm",      "-fopenmp", "-fopenmp", "-Isrc", "-Isrc",
                        "-isystem",     "inc", "-isystem", "inc",      "-o",       "app"};
            V want = {"c++", "a.o", "-z",       "relro", "-z",       "now", "-Wl,-rpath,x", "-Wl,-rpath,x",
                      "-lm", "-lm", "-fopenmp", "-Isrc", "-isystem", "inc", "-o",           "app"};
            V got = nob::dedupe_flags(linker);
            t.check(got == want, "dedupe only removes repeated standalone switches", nob::join(got, " "));
        }
        t.expect(
            t.nob({"help"}), 0,
            {"build script options:", "--mode VALUE", "how the app greets (default: plain)", "--openmp, --no-openmp"},
            {}, "help lists the script's options");

        t.expect(t.nob({"-v", "--openmp", "run", "feat"}), 0, {"openmp=yes", "probe "}, {}, "try_compile, --flag");
        auto verbose = t.nob({"-v", "--openmp", "rebuild"});
        auto count = [](const std::string& text, const std::string& what) {
            size_t n = 0;
            for (size_t p = text.find(what); p != std::string::npos; p = text.find(what, p + 1))
            {
                ++n;
            }
            return n;
        };
        std::string link_line, compile_line;
        {
            std::istringstream ss(verbose.output);
            std::string line;
            while (std::getline(ss, line))
            {
                if (line.find("-o build/debug/feat") != std::string::npos)
                {
                    link_line = line;
                }
                if (line.find("src/lib/feat.cpp") != std::string::npos && line.find(" -c ") != std::string::npos)
                {
                    compile_line = line;
                }
            }
        }
        t.check(count(link_line, "-fopenmp") == 1, "-fopenmp of a compile flag reaches the link line", link_line);
        t.check(count(compile_line, "-fopenmp") == 1, "duplicate flags are removed", compile_line);
        t.check(verbose.output.find("probe ") == std::string::npos, "try_compile results are cached", verbose.output);

        fs::create_directories(fs::absolute("tests/tmp/pkgconfig"));
        std::ofstream(fs::absolute("tests/tmp/pkgconfig/nobcpp-omp.pc"))
            << "Name: nobcpp-omp\nDescription: test\nVersion: 1\nCflags: -fopenmp -DNOBCPP_OMP=1\nLibs: -lm\n";
        nob::set_env("PKG_CONFIG_PATH", fs::absolute("tests/tmp/pkgconfig").string().c_str());
        auto pc = t.nob({"-v", "--pc", "rebuild"});
        std::string pc_link;
        {
            std::istringstream ss(pc.output);
            std::string line;
            while (std::getline(ss, line))
            {
                if (line.find("-o build/debug/feat") != std::string::npos)
                {
                    pc_link = line;
                }
            }
        }
        t.check(pc_link.find("-fopenmp") != std::string::npos && pc_link.find("-lm") != std::string::npos,
                "pkg-config: -fopenmp from --cflags is linked too", pc_link);

        if (nob::run_capture({"clang++", "--version"}).started)
        {
            t.expect(t.nob({"--cxx", "clang++", "run", "feat"}), 0, {"gpu=2"}, {}, "--cxx clang++");
            t.check(fs::exists(t.dir() / "build/debug-clang++/feat") && fs::exists(t.dir() / "build/debug/feat"),
                    "another compiler gets its own build directory");
        }
    }

    if (t.begin("mixed", "tests/fixtures/mixed"))
    {
        // -Werror is on: C++ flags on a C file, or a tool that gets linked, would fail the build
        t.expect(t.nob({"run"}), 0, {"hello from data.txt count=3 c=201112"}, {},
                 "C sources, a generator built and run by the same script; 'run' ignores the tool");
        t.expect(t.nob({}), 0, {"everything up to date"}, {}, "and nothing is rebuilt afterwards");
        t.write("src/clib/counter.h", nob::read_file(t.dir() / "src/clib/counter.h").value() + "\n");
        t.replace("src/clib/counter.h", "COUNTER_STEP 1", "COUNTER_STEP 5");
        t.expect(t.nob({"run"}), 0, {"src/clib/counter.c", "count=15"}, {}, "headers of C files are tracked");
        t.replace("src/toollib/quote.cpp", "\"\\\"\" + text", "\"\\\"new \" + text");
        t.expect(t.nob({"run"}), 0, {"new hello from data.txt"}, {"src/clib/counter.c"},
                 "a changed tool runs its command again");
        t.write("data.txt", "other data\n");
        t.expect(t.nob({"run"}), 0, {"new other data"}, {"tools/embed.cpp"},
                 "a changed input doesn't rebuild the tool");
        t.expect(t.nob({"release", "build", "app"}), 0, {"tools/embed.cpp", "release: built"}, {},
                 "building one target builds the tools it needs");
        const Result tree = t.nob({"tree"});
        t.expect(tree, 0, {"embed (executable", "src/clib/counter.c"}, {}, "tree shows both");
        t.check(tree.output.find("embed (executable") == tree.output.rfind("embed (executable"),
                "a tool that several commands run is listed once", tree.output);
        if (nob::run_capture({"clang++", "--version"}).started)
        {
            t.expect(t.nob({"--cxx", "clang++ -stdlib=libstdc++", "run"}), 0, {"count=15 c=201112"}, {},
                     "C sources with clang++, without its C++ options");
        }

        nob::Toolchain cl;
        cl.cxx = {"cl"};
        cl.family = nob::Family::Msvc;
        nob::Flags flags;
        flags.std = 20;
        flags.c_std = 17;
        const std::string c = nob::join(cl.compile_command(flags, "a.c", "a.obj", "", false), " ");
        const std::string cpp = nob::join(cl.compile_command(flags, "a.cpp", "a.obj", "", false), " ");
        t.check(c == "cl /nologo /std:c17 /TC /showIncludes /c a.c /Foa.obj", "command line of a C source with cl", c);
        t.check(cpp == "cl /nologo /EHsc /std:c++20 /showIncludes /c a.cpp /Foa.obj", "and of a C++ source", cpp);
    }

    if (t.begin("memory", "tests/fixtures/memory"))
    {
        // builds everything again and returns how many of the commands ran at the same time
        auto at_once = [&](const std::vector<std::string>& args, const std::string& what, const std::string& output) {
            t.write("hog.log", "");
            t.expect(t.nob(args), 0, {"built", output}, {}, what);
            int now = 0, most = 0;
            for (char event : nob::read_file(t.dir() / "hog.log").value_or(""))
            {
                now += event == '+' ? 1 : -1;
                most = std::max(most, now);
            }
            return most;
        };
        int most = at_once({"-j6", "--max-ram", "off", "build"}, "first build, no limit", "");
        t.check(most > 2, "without a limit many jobs run at once", std::to_string(most));
        t.expect(t.nob({"stats"}), 0, {"peak memory", " MB "}, {}, "stats shows the memory");
        most = at_once({"-j6", "--max-ram", "200M", "rebuild"}, "limited build", "limit 200 MB");
        t.check(most == 2, "a limit of 200 MB runs two 80 MB jobs at once", std::to_string(most));
        most = at_once({"-j6", "--max-ram=10M", "rebuild"}, "a limit that is too small for any job", "limit 10 MB");
        t.check(most == 1, "runs them one by one", std::to_string(most));
        most = at_once({"-j6", "--max-ram", "200M", "release", "build"}, "first build of another profile", "");
        t.check(most == 2, "takes the memory from the debug build", std::to_string(most));
        t.expect(t.nob({"--max-ram", "8"}), 2, {"invalid memory size '8'"}, {}, "a size needs a unit");

        t.check(nob::parse_memory("1.5 GB") == 1536ull << 20 && nob::parse_memory("48g") == 48ull << 30 &&
                    nob::parse_memory("800MiB") == 800ull << 20 && !nob::parse_memory("G") &&
                    !nob::parse_memory("-1G") && !nob::parse_memory("0M") && !nob::parse_memory("8 parsecs"),
                "memory sizes");
    }

    if (t.begin("shared_lib", "examples/02_shared_lib"))
    {
        t.expect(t.nob({"run"}), 0, {"plugin says 42"}, {}, "static lib inside a shared lib");
        t.touch("src/core/core.cpp");
        t.expect(t.nob({"run"}), 0, {"src/core/core.cpp", "plugin says 42"}, {"src/app/main.cpp"},
                 "changing the static lib relinks without recompiling the app");
    }

    if (t.begin("third_party", "examples/03_third_party"))
    {
        t.expect(t.nob({"run"}), 0, {"third party demo: hypotenuse(3, 4.5) = 5.408"}, {"warning"},
                 "system headers produce no warnings");
        t.touch("vendor/noisy_math/noisy_math.hpp");
        t.expect(t.nob({}), 0, {"src/app/main.cpp", "built 2/2"}, {}, "editing a system header still rebuilds");

        t.replace("nobcpp.cpp", "/*system=*/true", "/*system=*/false");
        t.expect(t.nob({}), 0, {"unused_counter", "2 warnings"}, {}, "without system the warnings appear");
        t.expect(t.nob({}), 0, {"2 warnings hidden in 1 unchanged file", "src/app/main.cpp"}, {"unused_counter"},
                 "unchanged files only show a warning count");
        t.expect(t.nob({"warnings"}), 0, {"unused_counter", "2 warnings in 1 file"}, {}, "'warnings' replays them");
        t.expect(t.nob({"warnings", "nomatch"}), 0, {"no warnings stored"}, {}, "'warnings' filters by path");
    }

    if (t.begin("profiles", "examples/04_profiles_and_tests"))
    {
        t.expect(t.nob({"run", "unit_tests"}), 0, {"all tests passed"}, {"src/app/main.cpp"},
                 "unit tests pass without building unrelated executables");
        t.check(!fs::exists(t.dir() / "build/debug/app"), "'run unit_tests' does not build 'app'");
        t.expect(t.nob({"run", "app", "--", "12"}), 0, {"[debug] 12! = 479001600"}, {"test_mathlib.cpp"},
                 "run passes arguments and reuses built libraries");
        t.check(fs::exists(t.dir() / "build/debug/obj/unit_tests/tests/test_main.cpp.o"),
                "partial build keeps objects of other targets");
        t.expect(t.nob({"run"}), 2, {"several executables"}, {}, "run asks which executable");

        // Explicit `build <target>`, shorthand `<profile> <target>`, and `rebuild <target>`
        t.expect(t.nob({"release", "mathlib"}), 0, {"src/mathlib/mathlib.cpp", "built 2/2"},
                 {"src/app/main.cpp", "test_mathlib.cpp"}, "shorthand '<profile> <target>' builds only that target");
        t.check(!fs::exists(t.dir() / "build/release/app") && !fs::exists(t.dir() / "build/release/unit_tests"),
                "building mathlib leaves executables unbuilt");
        t.expect(t.nob({"rebuild", "app"}), 0, {"src/app/main.cpp", "built 4/4"}, {"test_mathlib.cpp"},
                 "'rebuild <target>' rebuilds only that target and its deps");
        t.check(fs::exists(t.dir() / "build/debug/unit_tests"), "'rebuild app' does not delete other executables");

        t.expect(t.nob({"release", "lto", "run", "app"}), 0, {"[release]", "release+lto: built 4/4"},
                 {"test_mathlib.cpp"}, "profiles combine");
        t.expect(t.nob({"-p", "strict,release", "stats"}), 0, {"no timing data"}, {}, "stats per profile");
        t.expect(t.nob({"release", "lto", "stats"}), 0,
                 {"src/mathlib/mathlib.cpp", "sum of job times", "last build", "critical path", "best case"}, {},
                 "stats reports partial build times");
        t.expect(t.nob({"release", "lto"}), 0, {"release+lto: built 3/7"}, {},
                 "full build builds only the remaining targets");
        t.expect(t.nob({"release", "lto", "rebuild"}), 0, {"release+lto: built 7/7"}, {},
                 "full rebuild builds all targets");
        t.expect(t.nob({"release", "lto", "stats"}), 0,
                 {"src/mathlib/mathlib.cpp", "sum of job times", "last full build", "critical path", "best case"}, {},
                 "stats lists jobs and full build times");
        // only a handful of jobs: the best case must not claim to use 64 threads
        t.expect(t.nob({"-j64", "release", "lto", "stats"}), 0, {"best case"}, {"-j64"},
                 "the best case never uses more threads than there are jobs");
        t.replace("tests/test_mathlib.cpp", "factorial(5) == 120", "factorial(5) == 121");
        t.expect(t.nob({"run", "unit_tests"}), 1, {"CHECK failed"}, {}, "run returns the program's exit code");
    }

    if (t.begin("deps", "tests/fixtures/deps_project"))
    {
        // a local git repository with a tiny CMake library and a fake pkg-config package:
        // tests local out-of-source fetch (build/_deps/src), cmake, pkg-config and lockfile
        fs::path tmp = fs::absolute("tests/tmp");
        fs::path repo = tmp / "repos" / "greetlib";
        fs::path dep_src = t.dir() / "build" / "_deps" / "src";
        std::error_code ec;
        fs::remove_all(repo, ec);
        fs::create_directories(repo.parent_path());
        fs::copy("tests/fixtures/greetlib", repo, fs::copy_options::recursive);
        auto git = [&](std::vector<std::string> args) {
            std::vector<std::string> cmd = {"git",
                                            "-C",
                                            repo.string(),
                                            "-c",
                                            "user.name=nobcpp",
                                            "-c",
                                            "user.email=nobcpp@test",
                                            "-c",
                                            "commit.gpgsign=false"};
            nob::append(cmd, args);
            auto r = nob::run_capture(cmd);
            return r.output.substr(0, r.output.find('\n'));
        };
        nob::run_capture({"git", "init", "-q", "-b", "main", repo.string()});
        git({"add", "."});
        git({"commit", "-q", "-m", "v1"});
        std::string v1 = git({"rev-parse", "HEAD"});

        fs::create_directories(tmp / "pkgconfig");
        std::ofstream(tmp / "pkgconfig" / "nobcpp-fake.pc")
            << "Name: nobcpp-fake\nDescription: test\nVersion: 1.2.3\n"
               "Cflags: -I/nonexistent/fake/include -DNOBCPP_FAKE=7\nLibs: -lm\n";
        nob::set_env("NOBCPP_TEST_REPO", repo.string().c_str());

        // Lazy fetch() and pkg_config(): non-build commands must work offline even before
        // anything is fetched and even when pkg-config can't find the package
        nob::set_env("PKG_CONFIG_PATH", "");
        t.expect(t.nob({"--offline", "help"}), 0, {"usage:"}, {"fetching", "pkg-config"},
                 "help is lazy: no fetch and no pkg-config");
        t.expect(t.nob({"--offline", "tree"}), 0, {"greetlib", "nobcpp-fake"}, {"fetching"},
                 "tree is lazy: no fetch and no pkg-config");
        t.expect(t.nob({"--offline", "clean"}), 0, {"removed build/debug"}, {"fetching"},
                 "clean is lazy: no fetch and no pkg-config");
        t.check(!fs::exists(t.dir() / "nobcpp.lock") && !fs::exists(dep_src),
                "non-build commands do not write nobcpp.lock or create build/_deps/src");

        // A standalone target that doesn't link fetched/pkg-config deps builds completely offline
        fs::create_directories(t.dir() / "src/tool");
        t.write("src/tool/tool.cpp", "#include <iostream>\nint main() { std::cout << \"tool ok\\n\"; }\n");
        t.replace("nobcpp.cpp", "    return b.run();",
                  "    b.executable(\"tool\", \"src/tool\");\n    return b.run();");
        t.expect(t.nob({"--offline", "run", "tool"}), 0, {"tool ok"}, {"fetching"},
                 "building an independent target skips unused fetch/cmake/pkg-config deps");
        t.check(!fs::exists(t.dir() / "nobcpp.lock") && !fs::exists(dep_src),
                "independent target build leaves unused deps unfetched");

        nob::set_env("PKG_CONFIG_PATH", (tmp / "pkgconfig").string().c_str());

        t.expect(t.nob({"run", "app"}), 0,
                 {"fetching greetlib", "greetlib (cmake, main", "Debug) ready in",
                  "hello from greetlib v1, extra, fake=7, imported=1"},
                 {}, "fetches into build/_deps/src, builds out-of-source with cmake, pkg-config");
        t.check(fs::exists(dep_src / ("greetlib-" + v1.substr(0, 12))), "fetched sources live under build/_deps/src/");
        auto lock = nob::read_file(t.dir() / "nobcpp.lock");
        t.check(lock && lock->find("greetlib\t" + repo.string() + "\tmain\t" + v1) != std::string::npos,
                "nobcpp.lock pins the branch to its commit", lock.value_or("no nobcpp.lock"));
        t.expect(t.nob({"run", "app"}), 0, {"everything up to date", "greetlib v1"}, {"fetching", "ready in"},
                 "second build: no fetch, no cmake, no compile");

        t.write("../../repos/greetlib/src/version.hpp", "#define GREETLIB_VERSION \"v2\"\n");
        git({"commit", "-q", "-am", "v2"});
        t.expect(t.nob({"run", "app"}), 0, {"greetlib v1"}, {"fetching"},
                 "a new upstream commit is ignored, the lockfile wins");
        t.expect(t.nob({"update", "run", "app"}), 0,
                 {"nobcpp.lock: greetlib main", "(was " + v1.substr(0, 12) + ")", "fetching greetlib", "greetlib v2"},
                 {}, "'update' moves the branch to its new commit");
        t.expect(t.nob({"--offline", "run", "app"}), 0, {"greetlib v2"}, {"fetching"},
                 "--offline works with fetched sources in build/_deps/src");
        t.expect(t.nob({"release", "run", "app"}), 0, {"Release) ready in", "greetlib v2"}, {"fetching"},
                 "another build type builds the dependency again from build/_deps/src");

        // 'clean' keeps build/_deps, while 'cleanall' wipes build/ including fetched sources
        t.expect(t.nob({"clean"}), 0, {"removed build/debug"}, {}, "clean removes active profile");
        t.check(fs::exists(dep_src), "clean keeps build/_deps/src");
        t.expect(t.nob({"cleanall"}), 0, {"removed build"}, {}, "cleanall removes whole build/");
        t.check(!fs::exists(dep_src), "cleanall removes build/_deps/src too");
        t.expect(t.nob({"--offline", "run", "app"}), 1, {"not downloaded yet and --offline is set"}, {},
                 "--offline fails cleanly after cleanall");

        t.replace("nobcpp.cpp", ".targets = {\"greetlib::greetlib\"}",
                  ".targets = {\"greetlib::greetlib\"}, .options = {\"GREETLIB_LOUD=ON\"}");
        t.expect(t.nob({"run", "app"}), 0, {"fetching greetlib", "ready in", "HELLO FROM GREETLIB v2"}, {},
                 "changing a cmake option rebuilds the dependency");

        // updates by name and stale lockfile entries
        {
            std::ofstream(t.dir() / "nobcpp.lock", std::ios::app)
                << "ghost\thttps://example.invalid/ghost\tmain\t" << std::string(40, 'a') << "\n";
        }
        git({"commit", "-q", "--allow-empty", "-m", "v3"});
        std::string v3 = git({"rev-parse", "HEAD"});
        t.expect(t.nob({"update", "greetlib"}), 0,
                 {"nobcpp.lock: greetlib main → " + v3.substr(0, 12), "greetlib at the latest commit"}, {},
                 "'update <name>' updates that dependency");
        auto lock2 = nob::read_file(t.dir() / "nobcpp.lock");
        t.check(lock2 && lock2->find("ghost") != std::string::npos, "'update <name>' keeps other entries",
                lock2.value_or(""));
        t.expect(t.nob({"update", "nope"}), 2, {"'nope' is not a fetched dependency (fetched: greetlib)"}, {},
                 "'update' rejects unknown names");
        t.expect(t.nob({"update"}), 0, {"nobcpp.lock: removed ghost", "all fetched dependencies"}, {},
                 "'update' removes entries of dependencies that are not fetched anymore");

        // CRLF line endings in nobcpp.lock (e.g. git core.autocrlf on Windows) must still parse
        if (auto lock3 = nob::read_file(t.dir() / "nobcpp.lock"))
        {
            std::string crlf;
            for (char ch : *lock3)
            {
                if (ch == '\n')
                {
                    crlf += "\r\n";
                }
                else
                {
                    crlf += ch;
                }
            }
            t.write("nobcpp.lock", crlf);
        }
        t.expect(t.nob({"--offline", "run", "app"}), 0, {"HELLO FROM GREETLIB v2"}, {"fetching"},
                 "CRLF nobcpp.lock still resolves the pinned commit");

        // Fetching without .ref resolves HEAD via --symref and records the default branch name
        t.remove("nobcpp.lock");
        t.replace("nobcpp.cpp", ".ref = \"main\"", "");
        t.expect(t.nob({"run", "app"}), 0, {"nobcpp.lock: greetlib main →", "HELLO FROM GREETLIB v2"}, {},
                 "omitting .ref resolves default branch name in nobcpp.lock");
        t.expect(t.nob({"--offline", "run", "app"}), 0, {"everything up to date"}, {"fetching"},
                 "lockfile entry recorded from HEAD matches on offline rebuild");

        // Transitive CMake dependency probing: a CMake package whose *Config.cmake references
        // a target from d.depends without calling find_dependency() itself
        {
            fs::path wrap = tmp / "repos" / "greetwrap";
            fs::remove_all(wrap, ec);
            fs::create_directories(wrap);
            std::ofstream(wrap / "CMakeLists.txt")
                << "cmake_minimum_required(VERSION 3.16)\n"
                   "project(greetwrap CXX)\n"
                   "find_package(greetlib REQUIRED)\n"
                   "add_library(greetwrap INTERFACE)\n"
                   "target_link_libraries(greetwrap INTERFACE greetlib::greetlib)\n"
                   "target_compile_definitions(greetwrap INTERFACE GREETWRAP_OK=1)\n"
                   "install(TARGETS greetwrap EXPORT greetwrapTargets)\n"
                   "install(EXPORT greetwrapTargets NAMESPACE greetwrap:: FILE greetwrapConfig.cmake "
                   "DESTINATION lib/cmake/greetwrap)\n";
            nob::run_capture({"git", "init", "-q", "-b", "main", wrap.string()});
            nob::run_capture({"git", "-C", wrap.string(), "-c", "user.name=nobcpp", "-c", "user.email=nobcpp@test",
                              "-c", "commit.gpgsign=false", "add", "."});
            nob::run_capture({"git", "-C", wrap.string(), "-c", "user.name=nobcpp", "-c", "user.email=nobcpp@test",
                              "-c", "commit.gpgsign=false", "commit", "-q", "-m", "v1"});
            t.replace("nobcpp.cpp",
                      "    auto greetlib = b.cmake(src, {.targets = {\"greetlib::greetlib\"}, .options = "
                      "{\"GREETLIB_LOUD=ON\"}});",
                      "    auto greetlib = b.cmake(src, {.targets = {\"greetlib::greetlib\"}, .options = "
                      "{\"GREETLIB_LOUD=ON\"}});\n"
                      "    auto wrap_src = b.fetch(\"greetwrap\", {.git = \"" +
                          wrap.generic_string() +
                          "\"});\n"
                          "    auto greetwrap = b.cmake(wrap_src, {.targets = {\"greetwrap::greetwrap\"}, .depends = "
                          "{greetlib}});\n"
                          "    auto hdr = b.header_lib(\"greet_hdr\", src->dir() / \"include\", /*system=*/true);\n"
                          "    auto empty_hdr = b.header_lib(\"empty_hdr\");");
            t.replace("nobcpp.cpp", "    app->link(greetlib).link(extra).link(fake);",
                      "    app->link(greetwrap).link(extra).link(fake).link(hdr).link(empty_hdr);");
            t.expect(t.nob({"--offline", "tree"}), 0,
                     {"greet_hdr (header only → greetlib/include)", "empty_hdr (header only)"}, {"header only → )"},
                     "'tree' shows deferred header_lib include paths and omits empty arrows");
            t.expect(t.nob({"run", "app"}), 0, {"greetwrap", "ready in", "HELLO FROM GREETLIB v2"}, {},
                     "CMake probe finds d.depends packages before the main find_package");
        }

        t.replace("nobcpp.cpp", "greetlib::greetlib\"}", "greetlib::nope\"}");
        t.expect(t.nob({}), 1, {"dependency greetlib", "cmake import failed", "full log:"}, {},
                 "a broken dependency is reported with its log");
    }

    if (t.begin("import_flags", "examples/01_basic"))
    {
        // the CMake probe is a console program, a GUI program must not inherit that
        for (const char* flag : {"/subsystem:console", "-SUBSYSTEM:CONSOLE", "/MT", "-MDd", "/MD"})
        {
            t.check(nob::probe_link_flag(flag), std::string("dropped from CMake imports: ") + flag);
        }
        for (const char* flag : {"-lm", "/opt/md/lib.a", "-md5", "user32.lib", "/DEBUG", "-", "md"})
        {
            t.check(!nob::probe_link_flag(flag), std::string("kept: ") + flag);
        }
    }

    if (t.begin("nobcpp_deps", "examples/01_basic"))
    {
        // Prepare a standalone nobcpp library project both as a local folder and as a git repo
        fs::path tmp = fs::absolute("tests/tmp");
        fs::path local_lib = tmp / "repos" / "local_greeter";
        fs::path git_lib = tmp / "repos" / "git_greeter";
        std::error_code ec;
        fs::remove_all(local_lib, ec);
        fs::remove_all(git_lib, ec);
        fs::create_directories(local_lib);
        fs::copy("examples/01_basic", local_lib, fs::copy_options::recursive);
        fs::remove_all(local_lib / "build", ec);
        fs::remove(local_lib / "nobcpp", ec);
        fs::copy_file("nobcpp.hpp", local_lib / "nobcpp.hpp", fs::copy_options::overwrite_existing);
        // Make it self-contained (vendored nobcpp.hpp right next to nobcpp.cpp)
        {
            auto text = nob::read_file(local_lib / "nobcpp.cpp").value();
            for (size_t pos; (pos = text.find("../../nobcpp.hpp")) != std::string::npos;)
            {
                text.replace(pos, 16, "nobcpp.hpp");
            }
            std::ofstream(local_lib / "nobcpp.cpp", std::ios::trunc) << text;
        }
        fs::copy(local_lib, git_lib, fs::copy_options::recursive);
        nob::run_capture({"git", "init", "-q", "-b", "main", git_lib.string()});
        nob::run_capture({"git", "-C", git_lib.string(), "-c", "user.name=nobcpp", "-c", "user.email=nobcpp@test", "-c",
                          "commit.gpgsign=false", "add", "."});
        nob::run_capture({"git", "-C", git_lib.string(), "-c", "user.name=nobcpp", "-c", "user.email=nobcpp@test", "-c",
                          "commit.gpgsign=false", "commit", "-q", "-m", "v1"});

        // Consumer project links local_greeter via b.nobcpp(local_path)
        t.write("src/app/main.cpp", "#include \"greeter.hpp\"\n#include <iostream>\n"
                                    "int main() { std::cout << greet(\"local\") << \"\\n\"; }\n");
        t.write("nobcpp.cpp", "#include \"../../nobcpp.hpp\"\n"
                              "int main(int argc, char** argv) {\n"
                              "    nob::rebuild_self(__FILE__, argc, argv, {\"../../nobcpp.hpp\"});\n"
                              "    nob::Build b(argc, argv);\n"
                              "    b.flags.std = 20;\n"
                              "    auto g = b.nobcpp(\"../../repos/local_greeter\", {.targets = {\"greeter\"}});\n"
                              "    auto app = b.executable(\"app\", \"src/app\");\n"
                              "    app->link(g);\n"
                              "    return b.run();\n"
                              "}\n");
        t.expect(t.nob({"run"}), 0, {"local_greeter", "ready in", "Hello, local!"}, {},
                 "b.nobcpp(local_path) builds and links out-of-source");
        t.check(!fs::exists(local_lib / "build") && !fs::exists(local_lib / "compile_commands.json"),
                "b.nobcpp(local_path) never writes build artifacts into the dependency source dir");

        // Editing a .cpp in the local nobcpp dep triggers incremental rebuild + parent relink
        {
            std::ofstream(local_lib / "src/greeter/greeter.cpp", std::ios::trunc)
                << "#include \"greeter.hpp\"\nstd::string greet(const std::string& who) { return \"Hi, \" + who + "
                   "\"!\"; }\n";
            fs::last_write_time(local_lib / "src/greeter/greeter.cpp", fs::file_time_type::clock::now());
        }
        t.expect(t.nob({"run"}), 0, {"Hi, local!"}, {},
                 "editing source in local nobcpp dep rebuilds and relinks parent");

        // Editing a public header in the local nobcpp dep recompiles parent
        {
            std::ofstream(local_lib / "src/greeter/greeter.hpp", std::ios::trunc)
                << "#pragma once\n#include <string>\n#define GREETER_TAG \"v2\"\n"
                   "std::string greet(const std::string& who);\n";
            fs::last_write_time(local_lib / "src/greeter/greeter.hpp", fs::file_time_type::clock::now());
        }
        t.write("src/app/main.cpp", "#include \"greeter.hpp\"\n#include <iostream>\n"
                                    "int main() { std::cout << greet(GREETER_TAG) << \"\\n\"; }\n");
        t.expect(t.nob({"run"}), 0, {"Hi, v2!"}, {}, "initial build with header macro");
        {
            std::ofstream(local_lib / "src/greeter/greeter.hpp", std::ios::trunc)
                << "#pragma once\n#include <string>\n#define GREETER_TAG \"v3\"\n"
                   "std::string greet(const std::string& who);\n";
            fs::last_write_time(local_lib / "src/greeter/greeter.hpp", fs::file_time_type::clock::now());
        }
        t.expect(t.nob({"run"}), 0, {"Hi, v3!"}, {},
                 "editing header in local nobcpp dep recompiles parent automatically");

        // Now test b.nobcpp(b.fetch(...)) from git
        t.write("src/app/main.cpp", "#include \"greeter.hpp\"\n#include <iostream>\n"
                                    "int main() { std::cout << greet(\"fetched\") << \"\\n\"; }\n");
        t.write("nobcpp.cpp", "#include \"../../nobcpp.hpp\"\n"
                              "int main(int argc, char** argv) {\n"
                              "    nob::rebuild_self(__FILE__, argc, argv, {\"../../nobcpp.hpp\"});\n"
                              "    nob::Build b(argc, argv);\n"
                              "    b.flags.std = 20;\n"
                              "    auto g = b.nobcpp(b.fetch(\"git_greeter\", {.git = \"" +
                                  git_lib.generic_string() +
                                  "\"}));\n"
                                  "    auto app = b.executable(\"app\", \"src/app\");\n"
                                  "    app->link(g);\n"
                                  "    return b.run();\n"
                                  "}\n");
        t.expect(t.nob({"run"}), 0, {"fetching git_greeter", "git_greeter", "ready in", "Hello, fetched!"}, {},
                 "b.nobcpp(b.fetch(...)) fetches, auto-exports single library, builds and runs");
        t.expect(t.nob({"run"}), 0, {"everything up to date", "Hello, fetched!"}, {"fetching", "ready in"},
                 "second build reuses cached export without re-running child nobcpp");

        // A scoped target compiles sources of a fetched dependency, not of <scope>/build/_deps
        t.write("nobcpp.cpp",
                "#include \"../../nobcpp.hpp\"\n"
                "int main(int argc, char** argv) {\n"
                "    nob::rebuild_self(__FILE__, argc, argv, {\"../../nobcpp.hpp\"});\n"
                "    nob::Build b(argc, argv);\n"
                "    b.flags.std = 20;\n"
                "    auto src = b.fetch(\"git_greeter\", {.git = \"" +
                    git_lib.generic_string() +
                    "\"});\n"
                    "    auto greeter = b.scope(\"sub\").static_lib(\"greeter\", *src / \"src/greeter\");\n"
                    "    b.nobcpp(\"../../repos/local_greeter/\", {.targets = {\"greeter\"}});\n"
                    "    b.executable(\"app\", \"src/app\")->link(greeter);\n"
                    "    return b.run();\n"
                    "}\n");
        t.expect(t.nob({"run"}), 0, {"git_greeter/src/greeter/greeter.cpp", "Hello, fetched!"}, {"cannot read"},
                 "a target of a scope can use sources of a fetched dependency");
        t.expect(t.nob({"tree"}), 0, {"local_greeter (imported"}, {},
                 "b.nobcpp(\"dir/\") is named after the directory");
    }

    if (t.begin("regressions", "examples/01_basic"))
    {
        // Bucket 1 ergonomics: CXX with flags, default_compiler, has_header, exclude, build-dir flags, --build-dir
        t.write("src/greeter/greeter_demo.cpp", "this is broken syntax and must be excluded;\n");
        t.replace("nobcpp.cpp", "    auto greeter = b.static_lib(\"greeter\", \"src/greeter\");",
                  "    b.default_compiler({\"nobcpp_no_such_compiler_xyz\", \"c++\"}, \"int main() { return 0; }\");\n"
                  "    bool gui = b.flag(\"gui\", false, \"enable gui\", /*affects_build_dir=*/true);\n"
                  "    auto greeter = b.static_lib(\"greeter\");\n"
                  "    greeter->add_sources(\"src/greeter\", {.recursive = true, .exclude = {\"*_demo.cpp\"}});\n"
                  "    if (gui) greeter->define(\"GUI_ON=1\", true);\n"
                  "    if (b.has_header(\"vector\") && !b.has_header(\"nobcpp_no_such_header_xyz.hpp\"))\n"
                  "        greeter->define(\"HEADER_PROBE_OK=1\", true);");
        t.expect(t.nob({"--cxx", "c++ -DNOB_CXX_FLAG=1", "-v", "run"}), 0, {"-DNOB_CXX_FLAG=1", "Hello, nobcpp!"},
                 {"greeter_demo.cpp"}, "--cxx with flags, default_compiler, has_header and add_sources exclude work");
        t.expect(t.nob({"--build-dir", "custom_out", "run"}), 0, {"custom_out/debug/app", "Hello, nobcpp!"}, {},
                 "--build-dir overrides output directory");
        t.check(fs::exists(t.dir() / "custom_out/debug/app"), "--build-dir writes outputs there");
        t.expect(t.nob({}), 0, {"debug: built"}, {}, "default build in build/debug");
        t.expect(t.nob({"--gui"}), 0, {"debug: built"}, {}, "flag with affects_build_dir builds cleanly");
        t.check(fs::exists(t.dir() / "build/debug-gui/app"), "affects_build_dir puts --gui in build/debug-gui");
        t.expect(t.nob({}), 0, {"everything up to date"}, {},
                 "switching back from --gui reuses build/debug without recompiling");

        // Per-target sanitizer opt-out: greeter skips -fsanitize= while app keeps it
        t.replace("nobcpp.cpp", "    if (gui) greeter->define(\"GUI_ON=1\", true);",
                  "    if (gui) greeter->define(\"GUI_ON=1\", true);\n"
                  "    greeter->flags.sanitize = false;");
        {
            auto r = t.nob({"-p", "debug,asan", "-v", "run"});
            bool greeter_no_san = true;
            bool app_has_san = false;
            std::istringstream ss(r.output);
            std::string line;
            while (std::getline(ss, line))
            {
                if (line.find("greeter.cpp") != std::string::npos && line.find("-fsanitize=") != std::string::npos)
                {
                    greeter_no_san = false;
                }
                if (line.find("main.cpp") != std::string::npos && line.find("-fsanitize=") != std::string::npos)
                {
                    app_has_san = true;
                }
            }
            t.check(r.exit_code == 0 && r.output.find("Hello, nobcpp!") != std::string::npos && greeter_no_san &&
                        app_has_san,
                    "flags.sanitize = false opts a target out of profile sanitizers", r.output);
        }

        // CLI option prefix matching must not silently accept unknown flags
        t.expect(t.nob({"--cxxflags"}), 2, {"unknown option '--cxxflags'"}, {},
                 "--cxxflags is rejected instead of matching --cxx");
        t.expect(t.nob({"-pedantic"}), 2, {"unknown option '-pedantic'"}, {},
                 "-pedantic is rejected instead of matching -p");
        t.expect(t.nob({"--colorize"}), 2, {"unknown option '--colorize'"}, {},
                 "--colorize is rejected instead of matching --color");
        t.expect(t.nob({"-j8x"}), 2, {"invalid job count '8x'"}, {}, "-j8x is rejected as an invalid job count");

        // Corrupted cache (invalid numbers + CRLF) must recover instead of throwing
        t.write("build/debug/.nobcpp_cache",
                "nobcpp-cache 2\r\nE\tnot_hex\tbad_stamp\tbad_sec\tbuild/debug/app\tapp\r\n");
        t.expect(t.nob({}), 0, {"built 5/5"}, {"std::"}, "corrupted cache recovers cleanly without crashing");

        // Post-processing command taking a built library as input waits for it and reruns when rebuilt
        if (!nob::target_windows)
        {
            t.replace("nobcpp.cpp", "    return b.run();",
                      "    auto post = b.custom(\"post\");\n"
                      "    post->link(greeter);\n"
                      "    post->add_copy(b.output_dir() / \"libgreeter.a\", b.output_dir() / \"staged_greeter.a\");\n"
                      "    return b.run();");
            t.expect(t.nob({"rebuild"}), 0, {"debug: built 6/6"}, {},
                     "command depending on a built library waits for it on a clean parallel rebuild");
            t.check(fs::exists(t.dir() / "build/debug/staged_greeter.a"),
                    "post-processing command produces its output from the built library");
            t.touch("src/greeter/greeter.cpp");
            t.expect(t.nob({}), 0, {"src/greeter/greeter.cpp", "libgreeter.a", "built 4/6"}, {},
                     "rebuilding the library reruns the post-processing command");
        }

        // Cross-target codegen command: compiles must wait for linked target's commands
        // on clean builds, and recompile in the same build when the generated header updates
        t.write("gen_value.hpp.in", "#pragma once\n#define GEN_VALUE 111\n");
        t.write("src/app/main.cpp", "#include \"greeter.hpp\"\n#include \"gen_value.hpp\"\n#include <iostream>\n"
                                    "int main() { std::cout << greet(\"gen\") << \" \" << GEN_VALUE << \"\\n\"; }\n");
        t.replace("nobcpp.cpp", "    return b.run();",
                  "    auto codegen = b.custom(\"codegen\");\n"
                  "    auto gen_dir = b.output_dir() / \"gen\";\n"
                  "    codegen->add_copy(\"gen_value.hpp.in\", gen_dir / \"gen_value.hpp\")\n"
                  "            .include_dir(gen_dir);\n"
                  "    app->link(codegen);\n"
                  "    return b.run();");
        t.expect(t.nob({"rebuild"}), 0, {"debug: built"}, {},
                 "clean parallel build waits for linked target's generated header");
        t.expect(t.nob({"run"}), 0, {"Hello, gen! 111"}, {}, "executable sees initial generated header value");
        t.write("gen_value.hpp.in", "#pragma once\n#define GEN_VALUE 222\n");
        t.expect(t.nob({"run"}), 0, {"Hello, gen! 222"}, {},
                 "updating codegen input recompiles includers in the same build");

        // Transitive link_flags order: imported static lib A depending on imported static lib B
        // must appear as [libA, libB] on the link line (GNU ld resolves left to right)
        if (!nob::target_windows)
        {
            fs::create_directories(t.dir() / "prebuilt");
            t.write("prebuilt/b.cpp", "int prebuilt_b() { return 40; }\n");
            t.write("prebuilt/a.cpp", "int prebuilt_b(); int prebuilt_a() { return prebuilt_b() + 2; }\n");
            auto tc = nob::detect_toolchain(nob::default_compiler());
            std::string pre = (t.dir() / "prebuilt").string();
            auto run_cmd = [&](std::vector<std::string> cmd) { return nob::run_capture(cmd).exit_code == 0; };
            std::vector<std::string> cc_a = tc->cxx;
            nob::append(cc_a, {"-c", pre + "/a.cpp", "-o", pre + "/a.o"});
            std::vector<std::string> cc_b = tc->cxx;
            nob::append(cc_b, {"-c", pre + "/b.cpp", "-o", pre + "/b.o"});
            bool built_archives = run_cmd(cc_a) && run_cmd(cc_b) &&
                                  run_cmd({tc->ar, "rcs", pre + "/libpre_a.a", pre + "/a.o"}) &&
                                  run_cmd({tc->ar, "rcs", pre + "/libpre_b.a", pre + "/b.o"});
            t.check(built_archives, "built prebuilt test archives");
            t.write("src/app/main.cpp", "#include \"gen_value.hpp\"\n#include <iostream>\n"
                                        "int prebuilt_a();\n"
                                        "int main() { std::cout << \"ans=\" << prebuilt_a() << \"\\n\"; }\n");
            t.replace("nobcpp.cpp", "    app->link(codegen);",
                      "    auto imp_b = b.header_lib(\"imp_b\");\n"
                      "    imp_b->public_flags.link_flags.push_back(\"prebuilt/libpre_b.a\");\n"
                      "    auto imp_a = b.header_lib(\"imp_a\");\n"
                      "    imp_a->public_flags.link_flags.push_back(\"prebuilt/libpre_a.a\");\n"
                      "    imp_a->link(imp_b);\n"
                      "    app->link(codegen).link(imp_a);");
            t.expect(t.nob({"run"}), 0, {"ans=42"}, {},
                     "transitive link_flags are ordered dependents before dependencies");
        }

        // Cyclic target dependencies report an error instead of stack-overflowing
        t.replace("nobcpp.cpp", "    app->link(greeter);", "    app->link(greeter);\n    greeter->link(app);");
        t.expect(t.nob({}), 1, {"cyclic target dependency:"}, {},
                 "cyclic target dependency fails cleanly with an error");
        t.expect(t.nob({"tree"}), 0, {"(cycle)"}, {}, "'tree' handles cycles without crashing");
    }

    return t.summary();
}
