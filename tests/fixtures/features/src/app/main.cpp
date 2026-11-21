#include "feat.hpp"
#include "sub.hpp"
#include <cstdio>

int main()
{
#ifdef _OPENMP
    const char* openmp = "yes";
#else
    const char* openmp = "no";
#endif
    std::printf("mode=%s kern=%d gpu=%d sub=%d openmp=%s\n", feat_mode(), scale_kern(2), gpu_value(), sub_answer(),
                openmp);
}
