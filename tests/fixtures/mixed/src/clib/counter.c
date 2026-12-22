#include "counter.h"
#include <stdlib.h>

/* valid C that no C++ compiler accepts */
int count_to(int n)
{
    int* class = malloc(sizeof(int));
    if (!class)
    {
        return -1;
    }
    *class = 0;
    for (int i = 0; i < n; ++i)
    {
        *class += COUNTER_STEP;
    }
    const int result = *class;
    free(class);
    return result;
}

long c_standard(void)
{
    return __STDC_VERSION__;
}
