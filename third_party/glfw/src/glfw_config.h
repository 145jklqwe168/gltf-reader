// ==========================================================================
//  glfw_config.h  -  hand written replacement for the file GLFW's own CMake
//  build would generate.  We build GLFW straight from source inside the
//  Dev-C++ project, so this tiny header is all that is needed.
// ==========================================================================
#ifndef _glfw3_config_h_
#define _glfw3_config_h_

// Win32 backend
#define _GLFW_WIN32

// Use the bundled win32 clipboard / timing code paths
#define GLFW_BUILD_WIN32_CONSOLE 0

#endif // _glfw3_config_h_
