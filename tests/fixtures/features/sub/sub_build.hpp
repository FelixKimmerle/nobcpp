#pragma once
// How a subproject offers its targets: a function that takes a scope.
#include "../../../nobcpp.hpp"

inline std::shared_ptr<nob::Target> add_sub(nob::Scope s)
{
    auto sub = s.static_lib("sub", "src");
    sub->include_dir("include");
    return sub;
}
