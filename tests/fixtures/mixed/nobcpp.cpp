// Test project for C sources next to C++ ones, and for an executable of this build script
// (a code generator) that a command runs.
#include "../../nobcpp.hpp"

int main(int argc, char** argv)
{
    nob::rebuild_self(__FILE__, argc, argv, {"../../nobcpp.hpp"});

    nob::Build b(argc, argv);
    b.flags.std = 20;
    b.flags.c_std = 11;
    b.flags.warnings = nob::Warnings::Extra;
    b.flags.werror = true;

    // the tool links a library that must not end up in the app
    auto tool_lib = b.static_lib("tool_lib", "src/toollib");
    tool_lib->define("ONLY_FOR_THE_TOOL", /*is_public=*/true);
    auto embed = b.executable("embed", "tools");
    embed->link(tool_lib);

    const auto generated = b.output_dir() / "generated";
    auto gen = b.custom("gen");
    gen->add_command(embed, {"data.txt", (generated / "data.inc").string()}, {"data.txt"}, {generated / "data.inc"});
    gen->add_command(embed, {"data.txt", (generated / "again.inc").string()}, {"data.txt"}, {generated / "again.inc"});

    auto clib = b.static_lib("clib", "src/clib");
    clib->flags.compile_flags = {"-fno-rtti"}; // C++ only, gcc -Werror rejects it for C

    auto plugin = b.shared_lib("plugin", "src/plugin"); // position independent, the tool is not
    plugin->link(gen).link(clib);
    plugin->include_dir(generated, /*is_public=*/false);
    auto app = b.executable("app", "src/app");
    app->link(plugin);

    return b.run();
}
