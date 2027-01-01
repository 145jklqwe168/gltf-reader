@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"
echo === glTF player build ===

set "BIN="
for %%P in ("C:\Program Files (x86)\Dev-Cpp\MinGW64\bin" "C:\Program Files\Dev-Cpp\MinGW64\bin" "C:\Dev-Cpp\MinGW64\bin" "C:\Program Files (x86)\Dev-Cpp\MinGW32\bin" "C:\Program Files\Dev-Cpp\MinGW32\bin" "C:\Dev-Cpp\MinGW32\bin" "C:\TDM-GCC-64\bin" "C:\TDM-GCC-32\bin") do (
    if not defined BIN if exist "%%~P\g++.exe" set "BIN=%%~P"
)
if defined BIN (
    set "PATH=!BIN!;%PATH%"
    echo compiler: !BIN!\g++.exe
) else (
    g++ --version >nul 2>nul
    if errorlevel 1 (
        echo.
        echo [ERROR] g++ not found. Install Dev-C++ 5.11 or TDM-GCC, or run from
        echo         a command prompt where g++ is on PATH.
        exit /b 1
    )
    echo compiler: g++ from PATH
)

set "INC=-Ithird_party -Ithird_party/glad -Ithird_party/glfw/include -Ithird_party/glfw/src -Ithird_party/imgui -Ithird_party/imgui/backends -Isrc"
set "CPPFLAGS=-std=c++14 -O2 %INC%"
set "CFLAGS=-std=gnu99 -O2 %INC%"
if not exist build mkdir build

echo [1/3] C++ sources
g++ %CPPFLAGS% -c main.cpp -o build/main.o
if errorlevel 1 goto :fail
g++ %CPPFLAGS% -c src/model.cpp -o build/model.o
if errorlevel 1 goto :fail
g++ %CPPFLAGS% -c src/cgltf_impl.cpp -o build/cgltf_impl.o
if errorlevel 1 goto :fail
for %%F in (imgui imgui_draw imgui_tables imgui_widgets) do (
    g++ %CPPFLAGS% -c third_party/imgui/%%F.cpp -o build/%%F.o
    if errorlevel 1 goto :fail
)
g++ %CPPFLAGS% -c third_party/imgui/backends/imgui_impl_glfw.cpp -o build/imgui_impl_glfw.o
if errorlevel 1 goto :fail
g++ %CPPFLAGS% -c third_party/imgui/backends/imgui_impl_opengl2.cpp -o build/imgui_impl_opengl2.o
if errorlevel 1 goto :fail

echo [2/3] C sources
gcc %CFLAGS% -c third_party/glad/gl.c -o build/glad.o
if errorlevel 1 goto :fail
for %%F in (context init input monitor window vulkan wgl_context egl_context osmesa_context win32_init win32_joystick win32_monitor win32_time win32_thread win32_window) do (
    gcc %CFLAGS% -c third_party/glfw/src/%%F.c -o build/glfw_%%F.o
    if errorlevel 1 goto :fail
)

echo [3/3] link
g++ build/*.o -o player.exe -static -lopengl32 -lgdi32 -luser32 -lshell32 -ldinput8 -ldxguid -static-libgcc -static-libstdc++
if errorlevel 1 goto :fail

echo.
echo === OK: player.exe ===
echo run:  player.exe "model path.glb"
echo       player.exe           (reads box.gltf next to the exe)
exit /b 0

:fail
echo.
echo [ERROR] build failed, see the message above
exit /b 1
