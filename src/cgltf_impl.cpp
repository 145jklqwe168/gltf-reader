// ---------------------------------------------------------------------------
//  cgltf_impl.cpp
//  cgltf is a single header library that needs exactly one translation unit to
//  instantiate its implementation.
//
//  It is compiled as C++ on purpose: cgltf is written in C99 (it declares loop
//  variables inside "for"), and Dev-C++ / TDM-GCC compiles plain .c files as
//  C89 by default, which rejects that.  Building it as C++ (the project already
//  uses -std=c++14) sidesteps the whole problem and the library is C++ clean.
// ---------------------------------------------------------------------------
#define CGLTF_IMPLEMENTATION
#include "cgltf/cgltf.h"
