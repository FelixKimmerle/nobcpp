#include "plugin.hpp"
#include "counter.h"

#ifdef ONLY_FOR_THE_TOOL
#error "flags of a tool's libraries must not reach the target whose command runs it"
#endif

std::string plugin_text()
{
    const char* data =
#include "data.inc"
        ;
    return std::string(data) + " count=" + std::to_string(count_to(3)) + " c=" + std::to_string(c_standard());
}
