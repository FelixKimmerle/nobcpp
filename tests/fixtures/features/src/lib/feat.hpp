#pragma once

int scale_kern(int x);    // kernels/scale.kern, compiled by the second "language"
int gpu_value();          // gpu/stub.cpp, compiled by a command into an object
const char* feat_mode();
