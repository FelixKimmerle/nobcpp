# nobcpp

> **⚠️ WARNING: Pre-Alpha Software**  
> nobcpp is in a very early stage of development.  
> Expect bugs, missing features, and breaking changes.  
> Large parts of the code, tests, and documentation were written with LLM assistance.  
> **Do not use in production or for critical projects (yet)!**

**nobcpp** is a C++-only build tool loosely inspired by [nob](https://github.com/tsoding/nob.h), designed to simplify and accelerate the build process for large, modular C++ projects.

- **Self-contained:** Can be bootstrapped with only a C++20 compiler, no external dependencies required.
- **Self-rebuilding:** Automatically rebuilds itself if the build process definition changes.
- **Portable:** Linux, Windows (MSVC `cl`, `clang-cl`, MSYS2/MinGW) and gcc/clang compatible compilers. The compiler family is detected by probing it, not by its name. Windows support is implemented but still untested.

## Quick start

Copy `nobcpp.hpp` into your project and write a `nobcpp.cpp` next to it:

```cpp
#include "nobcpp.hpp"

int main(int argc, char** argv)
{
    nob::rebuild_self(__FILE__, argc, argv, {"nobcpp.hpp"});

    nob::Build b(argc, argv);
    b.flags.std = 20;

    auto lib = b.static_lib("greeter", "src/greeter");
    auto app = b.executable("app", "src/app");
    app->link(lib);

    return b.run();
}
```

```sh
c++ -std=c++20 -o nobcpp nobcpp.cpp      # Linux / MSYS2, once
cl /nologo /std:c++20 /EHsc nobcpp.cpp   # MSVC developer prompt, once
./nobcpp                                 # debug build
./nobcpp release run -- arg              # release build, then run
./nobcpp -p release,asan --cxx clang++   # profiles combine, any compiler
./nobcpp stats                           # compile time per translation unit
./nobcpp help
```

## Examples

Each example is a complete project, build it from inside its directory with
`c++ -std=c++20 -o nobcpp nobcpp.cpp && ./nobcpp run`.

| example | shows |
| --- | --- |
| [01_basic](examples/01_basic/nobcpp.cpp) | executable + static library, nested source directories |
| [02_shared_lib](examples/02_shared_lib/nobcpp.cpp) | shared library bundling a static one (`-fPIC`, soname, rpath), private defines, dll exports |
| [03_third_party](examples/03_third_party/nobcpp.cpp) | header only library as system headers, public defines, system libraries |
| [04_profiles_and_tests](examples/04_profiles_and_tests/nobcpp.cpp) | custom and overridden profiles, profile/compiler dependent flags, several executables, unit tests outside `src/` |
| [05_sdl3_imgui](examples/05_sdl3_imgui/nobcpp.cpp) | fetched SDL3 (built with CMake) and Dear ImGui docking (built by nobcpp) |
| [06_sfml](examples/06_sfml/nobcpp.cpp) | fetched SFML 3 as a static library, with the settings for SFML 2 |

## Dependencies

```cpp
// SDL3 is a CMake project: built once per build type, its targets are imported
auto sdl = b.cmake(b.fetch("SDL3", {.git = "https://github.com/libsdl-org/SDL", .ref = "release-3.4.18"}),
                   {.targets = {"SDL3::SDL3-static"}, .options = {"SDL_SHARED=OFF", "SDL_STATIC=ON"}});

// ImGui is a few .cpp files: compiled by nobcpp with your compiler and profile
auto imgui_src = b.fetch("imgui", {.git = "https://github.com/ocornut/imgui", .ref = "docking"});
auto imgui = b.static_lib("imgui");
imgui->add_sources(imgui_src->dir(), false).add_source(*imgui_src / "backends/imgui_impl_sdl3.cpp");
imgui->link(sdl);

// Another nobcpp project (from git, or a local path like "../mesh_tools"):
auto mesh = b.nobcpp(b.fetch("mesh_tools", {.git = "https://example.com/mesh_tools", .ref = "v1.2.0"}),
                     {.targets = {"mesh_io"}});

// or what is installed on the system
auto zlib = b.pkg_config("zlib");
```

- **`fetch`** downloads a git repository (or a `.tar.gz`/`.zip` with `.url`) into `build/_deps/src/` inside the project, once per commit. Sources and build artifacts stay strictly separated (never built in source).
- **`nobcpp.lock`** pins tags and branches to the commit they had when first used, see below. Commit it.
- **`cmake`** configures, builds and installs the project out-of-source into `build/_deps/<name>-<build type>-<hash>/` with your compiler (static, PIC, Debug/Release from the active profile). A tiny probe project then asks CMake, through its file API, what the targets need: include directories (used as system headers), defines and every transitive library. Nothing is rebuilt until the version, options, compiler or build type change.
- **`nobcpp`** builds another nobcpp project (fetched or a local path like `"../mesh_tools"`) out-of-source into `build/_deps/` and imports its targets. Fetched commits are cached; local paths build incrementally and track header edits.
- **Versions per project:** every project has its own lockfile and `build/_deps/`, so one project on SFML 2 and another on SFML 3 never collide.
- Needs `git` (and `curl`/`tar` for archives), `cmake` 3.16+ for `cmake()`, and uses `ninja` when it is installed.

### Versions and updates

What you write in `nobcpp.cpp` decides how a dependency is pinned:

| In `nobcpp.cpp` | Meaning | `nobcpp.lock` |
|---|---|---|
| `.commit = "d88f238..."` | exactly this commit | not needed, it can never move |
| `.ref = "v1.3.1"` | a tag, normally fixed | pinned to its commit |
| `.ref = "docking"` | a branch, moves with every upstream push | pinned to its commit |
| neither | the default branch (`HEAD`) | pinned to its commit (with the resolved branch name) |

The first time a tag or branch is used, nobcpp looks up its commit (`git ls-remote`) and writes `name  url  ref  commit` into `nobcpp.lock`. From then on that commit is built, without asking the server, on every machine that has the lockfile, even when the branch moves upstream. Fetched sources are only downloaded once per commit.

How to update:

| You want | Do |
|---|---|
| another version | change `.ref` (or `.commit`, `.git`) in `nobcpp.cpp`. The lock entry no longer matches, the new ref is looked up on the next build: `nobcpp.lock: imgui v1.92.0 → 1a2b3c4d5e6f (was d88f238d1d36)` |
| the newest commit of the same branch / tag | `./nobcpp update imgui` (several names possible) |
| everything newest | `./nobcpp update`, also removes lock entries of dependencies the build script doesn't fetch anymore |
| to build without network | `--offline`: only already fetched sources in `build/_deps/src` are used, anything missing is an error |

Deleting a line in `nobcpp.lock` has the same effect as `update <name>`; deleting the whole file the same as `update`, except that stale entries are only removed by `update`. A normal build never removes entries: a dependency fetched conditionally (e.g. only when Python is installed) keeps its pin on machines where it is skipped.

Both fetched sources (`build/_deps/src/`) and dependency builds (`build/_deps/<name>-.../`) live under `build/`: `clean` removes only the active profile (`build/debug/`), while `cleanall` wipes `build/` completely for a clean slate.


## Build script features

### Options of your own

```cpp
const std::string gpu = b.option("gpu", "auto", "GPU backend: auto, hip, cuda or none");
const bool openmp = b.flag("openmp", true, "use OpenMP");
const bool gui = b.flag("gui", false, "build GUI", /*affects_build_dir=*/true);
```

`./nobcpp --gpu hip --no-openmp release` (also `--gpu=hip`, `--openmp=false`). `help` lists them under *build script options*, unknown options are still errors. Setting `affects_build_dir = true` gives non-default values their own build directory (e.g. `build/debug-gui/`).

### Compile probes & compiler selection

```cpp
b.default_compiler({"g++-15", "g++-14", "c++"}); // ignored when --cxx or $CXX is set
if (b.try_compile("#include <omp.h>\nint main() { return omp_get_max_threads(); }", {"-fopenmp"}))
    lib->flags.compile_flags.push_back("-fopenmp");
if (b.has_header("X11/Xcursor/Xcursor.h")) { ... }
auto zlib = b.has_pkg_config("zlib") ? b.pkg_config("zlib") : b.cmake(...);
```

`try_compile` (like CMake's `check_cxx_source_compiles`) and `has_header` compile with the active compiler and `b.flags.std`. Results are cached in `build/probes/` per compiler, flags and source, so probes cost nothing after the first run. Failed probes leave their compiler output in a `.log` next to it. `add_sources(dir, {.recursive = false, .exclude = {"*_demo.cpp"}})` excludes matching files.

### C sources

`.c` files next to C++ ones just work: `add_sources()` picks them up and they are compiled as C by the same compiler (`g++ -x c`, which runs the same C compiler as `gcc`; `cl /TC`). So there is no second compiler to configure, and `--cxx clang++` or a cross compiler applies to both. They get the target's flags except those only C++ knows (`-std=c++20`, `-fno-rtti`, ...). `b.flags.c_std = 11` (or per target) sets the C standard, without it the compiler's default is used.

### Tools: running an executable of your own build

```cpp
auto embed = b.executable("embed", "tools");      // a code generator
auto font = b.custom("font");
font->add_command(embed, {"font.ttf", out}, {"font.ttf"}, {out});   // embed font.ttf <out>
app->link(font);
```

The tool is built first, with the active profile, and the command reruns when its inputs or the tool change. Neither the tool nor what it links ends up in `app`. `run` without a name ignores tools.

### Other compilers (HIP, CUDA, ...)

```cpp
b.add_language({.extensions = {".cu"}, .compiler = {"hipcc"}, .flags = {"-x", "hip", "--offload-arch=gfx1201"}});
auto kernels = b.static_lib("kernels", "gpu");   // picks up gpu/*.cu
kernels->link_lib("amdhip64");
```

Register the language before adding sources. Its files are compiled with a gcc style command line (`-c`, `-o`, `-MD -MF`), so headers they include are tracked like for C++ (works with `hipcc` and `nvcc`). The target's `-std`, `-O`, `-g`, `-D`, `-I` and `-isystem` are passed along (`.inherit_flags = false` to stop that), warnings, sanitizers and raw compile flags are not. Objects are linked by the C++ compiler, runtime libraries go into `link_lib` / `link_flags`.

### Objects from commands

```cpp
auto obj = b.output_dir() / "gpu.o";
lib->add_command({"hipcc", "-c", "gpu/kernels.hip", "-o", obj.string()}, {"gpu/kernels.hip"}, {obj});
lib->add_object(obj);   // archived into the library (linked into an executable / shared library)
```

The archive or link waits for the command and reruns whenever the object changes. On a `custom` target the object goes into everything that links it. Files among `link_flags` are link inputs too: when one changes, the link reruns.

### Flags on the link line

Flags that matter for compiling and linking (`-fopenmp`, `-pthread`, `-fsanitize=...`, `-flto`, `--coverage`, ...) given as compile flags are put on the link line as well, also those from pkg-config's `--cflags`. Repeated switches are removed from command lines; libraries, files and `-Wl,` keep their order and repetitions.

### Subprojects

A project that others use together with its build logic offers a function that takes a `nob::Scope`, in a header:

```cpp
// ASTra/astra_build.hpp
inline std::shared_ptr<nob::Target> add_astra(nob::Scope s)
{
    auto lib = s.static_lib("astra", "src");             // ASTra/src
    lib->include_dir("include");                         // ASTra/include
    if (s.build().flag("openmp", true, "use OpenMP")) lib->public_flags.compile_flags.push_back("-fopenmp");
    return lib;
}
```

ASTra's own `nobcpp.cpp` calls `add_astra(b.scope("."))`, another project `add_astra(b.scope("../ASTra"))` and lists `"../ASTra/astra_build.hpp"` in the dependencies of `rebuild_self`. Relative paths given to a scope's targets (sources, include directories, objects, copies) are relative to its root; command arguments are passed unchanged, `s.path("gpu/x.hip")` makes them relative to the root. Options, probes and target names are shared by all scopes.

### Memory

nobcpp records the peak memory of every job. A new job starts when the expected peaks of all running jobs and its own fit into the limit, and when that much memory is really free at the moment. If the next job doesn't fit, a smaller one goes first; one job always runs, however big it is.

| | |
|---|---|
| default | the RAM that is available when the build starts, swap is never planned in |
| `--max-ram 8G` | at most that much |
| `--max-ram 48G` with 32 GB of RAM | also use 16 GB of swap, on purpose |
| `--max-ram off` | only `-j` limits the build |

Files without a record take the value of another profile. In the very first build they count as much as the big ones among the files compiled so far, at least 512 MB until 20 are known, so that build can still go over the limit. Two things are not covered: `cmake()` dependencies, which are built by their own build system, and a parallel LTO link (`-flto=auto`), of whose processes only the largest is recorded. On macOS there is no default limit, `--max-ram` works.

### Names, compilers and build directories

- A library and an executable may share a name (`libastra.a` and `astra`); `run astra` runs the executable.
- A compiler chosen with `--cxx` gets its own build directory (`build/release-clang++`), so comparing gcc and clang never mixes or overwrites outputs. `b.compiler_in_build_dir = true` adds the default compiler too.

## Tests

```sh
c++ -std=c++20 -o tests/run tests/run.cpp   # from the repository root, once
./tests/run [filter]
```

Builds every example from scratch in `tests/tmp/` and checks incremental builds, profile switches, deleted headers, error reporting, warning replay, self-rebuilds and more. The dependency tests use a local git repository and need `git`, `cmake` and `pkg-config`, but no network. Examples 05 and 06 download SDL3, ImGui and SFML and are not part of the tests.

## Features

- **Parallel builds** scheduled by critical path, using the durations of previous builds.
- **Memory aware:** jobs only start while their expected memory fits into the RAM that was available when the build started, so many cores with little RAM don't end in swap or the OOM killer, see [Memory](#memory).
- **Incremental builds** that also notice changed flags, deleted headers and profile switches.
- **Automatic header dependency tracking** (`-MD` / `/showIncludes`).
- **Composable profiles:** `debug`, `release`, `relwithdebinfo`, `asan`, `tsan` built in, each combination gets its own build directory (`build/release-asan/`).
- **Readable output:** a progress bar with an ETA, and at the end one block of diagnostics per file, sorted by file, with an error/warning summary.
- **Warnings don't get lost:** files that weren't recompiled only show a count of their stored warnings, `./nobcpp warnings [filter]` replays them.
- **Quiet third party code:** `b.header_lib("json", "third_party/json", /*system=*/true)` or `target->system_include_dir(dir)` include headers as system headers (`-isystem` / `/external:I`), so their warnings don't drown yours. Changes to them still trigger rebuilds.
- **Dependencies:** fetch git repositories or archives, build CMake or nobcpp projects and import their targets, use pkg-config, all pinned in `nobcpp.lock`.
- **Custom steps:** `target->add_command({"glslc", "a.vert", "-o", out}, {"a.vert"}, {out})` reruns when an input changes (and waits for any input produced by an earlier job, such as a linked library), `add_copy(from, to)` copies files or directories (e.g. resources next to the executable), `b.custom("shaders")` groups them. `output_name` overrides a file name (Python modules).
- **Flag precedence:** global flags < profile < flags of linked libraries < the target's own flags, so `imgui->flags.opt = nob::Opt::O3` stays optimized in debug builds and `imgui->flags.sanitize = false` opts a target out of profile sanitizers.
- **Progress with a remaining time:** elapsed time plus `~12s left (≈20s)`, blue when it comes from recorded job times, yellow when part of it is estimated. Durations are kept across `clean`/`rebuild` (a failed compile keeps the last good time). New files are estimated from their size with a model fitted to the timed ones (`t = a·size^k`, k is usually ~0.2: includes matter more than size). Without any history the forecast appears once the build has timed enough files itself. The summary shows how good the forecast was.
- **Build stats:** `./nobcpp stats` shows how long every translation unit took, how much memory it needed, and the peak a full build can reach.
- **compile_commands.json** is written on every build.

## Goals

- Make building large, modular C++ projects straightforward and fast.
- Minimize external dependencies, nobcpp is implemented in pure C++.
- Provide a clean and scalable alternative to traditional build systems.

---

> There are n build tools out there, and they all suck.  
> When I'm finished with this project, there will be n+1 build tools and they will all suck.

 *Feedback, suggestions, and contributions are welcome!*
