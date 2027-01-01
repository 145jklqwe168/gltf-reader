// ---------------------------------------------------------------------------
//  glTF animation player  (OpenGL 2.1 + GLFW + glad + Dear ImGui + cgltf)
//
//  用法 / usage:
//      player.exe "D:\models\scene.glb"
//      player.exe                       -> reads box.gltf next to the exe
//
//  鼠标 / mouse:
//      left drag  = pan    right drag = orbit    wheel = zoom
//      bottom bar = scrub the animation
// ---------------------------------------------------------------------------
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>

#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "imgui/imgui.h"
#include "imgui/backends/imgui_impl_glfw.h"
#include "imgui/backends/imgui_impl_opengl2.h"

#include "camera.h"
#include "model.h"
#include "playbar.h"
#include "timeline.h"
#include "ui_strings.h"

#ifdef _WIN32
#  include <windows.h>
#  include <direct.h>
#else
#  include <dirent.h>
#  include <unistd.h>
#  include <sys/stat.h>
#endif

bool g_cjk = false;   // flipped on in main() when a CJK font could be loaded

// ---------------------------------------------------------------------------
//  small path helpers
// ---------------------------------------------------------------------------
static std::string ExeDir() {
    char buf[4096];
#ifdef _WIN32
    DWORD n = GetModuleFileNameA(NULL, buf, sizeof(buf));
    if (n == 0) return std::string(".");
    buf[n] = 0;
#else
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return std::string(".");
    buf[n] = 0;
#endif
    std::string s(buf);
    size_t p = s.find_last_of("/\\");
    if (p == std::string::npos) return std::string(".");
    return s.substr(0, p);
}

static bool IsDir(const std::string& path) {
#ifdef _WIN32
    DWORD a = GetFileAttributesA(path.c_str());
    return (a != INVALID_FILE_ATTRIBUTES) && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return false;
    return (st.st_mode & S_IFMT) == S_IFDIR;
#endif
}

static std::string JoinPath(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    char last = a[a.size() - 1];
    if (last == '/' || last == '\\') return a + b;
    return a + "/" + b;
}

static std::string BaseName(const std::string& p) {
    size_t s = p.find_last_of("/\\");
    return (s == std::string::npos) ? p : p.substr(s + 1);
}

static std::string ParentPath(const std::string& p) {
    std::string s = p;
    if (!s.empty() && (s[s.size() - 1] == '/' || s[s.size() - 1] == '\\')) s.erase(s.size() - 1);
    size_t f = s.find_last_of("/\\");
    if (f == std::string::npos) return std::string(".");
    std::string up = s.substr(0, f);
    if (up.empty()) up = "/";
    return up;
}

static bool HasModelExt(const std::string& name) {
    size_t d = name.find_last_of('.');
    if (d == std::string::npos) return false;
    std::string e = name.substr(d + 1);
    for (size_t i = 0; i < e.size(); ++i) e[i] = (char)tolower((unsigned char)e[i]);
    return e == "gltf" || e == "glb";
}

// ---------------------------------------------------------------------------
//  a very small built-in file browser (no Win32 dialog, works everywhere)
// ---------------------------------------------------------------------------
struct FileDialog {
    bool open;
    std::string dir;
    std::vector<std::string> dirs;
    std::vector<std::string> files;
    std::string error;

    FileDialog() : open(false) {}

    void Refresh() {
        dirs.clear();
        files.clear();
        error.clear();
#ifdef _WIN32
        std::string pattern = JoinPath(dir, "*");
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) { error = "cannot list this folder"; return; }
        do {
            if (std::strcmp(fd.cFileName, ".") == 0 || std::strcmp(fd.cFileName, "..") == 0) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) dirs.push_back(fd.cFileName);
            else if (HasModelExt(fd.cFileName)) files.push_back(fd.cFileName);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
#else
        DIR* d = opendir(dir.c_str());
        if (!d) { error = "cannot list this folder"; return; }
        struct dirent* e;
        while ((e = readdir(d)) != NULL) {
            if (std::strcmp(e->d_name, ".") == 0 || std::strcmp(e->d_name, "..") == 0) continue;
            std::string full = JoinPath(dir, e->d_name);
            if (IsDir(full)) dirs.push_back(e->d_name);
            else if (HasModelExt(e->d_name)) files.push_back(e->d_name);
        }
        closedir(d);
#endif
        // plain ASCII sort, keeps the list stable between frames
        for (size_t i = 0; i + 1 < dirs.size(); ++i)
            for (size_t j = 0; j + 1 < dirs.size() - i; ++j)
                if (dirs[j] > dirs[j + 1]) { std::string t = dirs[j]; dirs[j] = dirs[j + 1]; dirs[j + 1] = t; }
        for (size_t i = 0; i + 1 < files.size(); ++i)
            for (size_t j = 0; j + 1 < files.size() - i; ++j)
                if (files[j] > files[j + 1]) { std::string t = files[j]; files[j] = files[j + 1]; files[j + 1] = t; }
    }

    void Open(const std::string& startDir) {
        dir = startDir;
        open = true;
        Refresh();
    }

    // returns true and fills 'chosen' when the user picked a model
    bool Draw(std::string& chosen) {
        if (!open) return false;
        bool picked = false;
        ImGui::SetNextWindowSize(ImVec2(560, 380), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImVec2(80, 80), ImGuiCond_FirstUseEver);
        bool keep = true;
        if (ImGui::Begin(T("打开模型", "Open model"), &keep,
                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
            if (ImGui::Button(T("上一级", "Up"))) {
                dir = ParentPath(dir);
                Refresh();
            }
            ImGui::SameLine();
            ImGui::Text("%s", dir.c_str());
            ImGui::Separator();
            ImGui::BeginChild("##list", ImVec2(0, -30), true);
            for (size_t i = 0; i < dirs.size(); ++i) {
                std::string label = "[DIR] " + dirs[i];
                if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick)) {
                    if (ImGui::IsMouseDoubleClicked(0)) {
                        dir = JoinPath(dir, dirs[i]);
                        Refresh();
                    }
                }
            }
            for (size_t i = 0; i < files.size(); ++i) {
                if (ImGui::Selectable(files[i].c_str(), false, ImGuiSelectableFlags_AllowDoubleClick)) {
                    if (ImGui::IsMouseDoubleClicked(0)) {
                        chosen = JoinPath(dir, files[i]);
                        picked = true;
                        open = false;
                    }
                }
            }
            if (!error.empty()) ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s", error.c_str());
            ImGui::EndChild();
            ImGui::TextDisabled("%s", T("双击 .gltf / .glb 打开", "double click a .gltf or .glb"));
        }
        ImGui::End();
        if (!keep) open = false;
        if (picked) open = false;
        return picked;
    }
};

// ---------------------------------------------------------------------------
//  info window (top left)
// ---------------------------------------------------------------------------
static void DrawInfo(const Model& m, int animIndex) {
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(330, 0), ImGuiCond_FirstUseEver);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::Begin(T("模型信息", "Model"), NULL, flags)) {
        ImGui::Text("%s", BaseName(m.fileName).c_str());
        ImGui::Text("%s", m.format.c_str());
        ImGui::Text("%.1f KB", (double)m.fileSize / 1024.0);
        ImGui::Separator();
        ImGui::Text("nodes %d   meshes %d   materials %d", m.nodeCount, m.meshCount, m.materialCount);
        ImGui::Text("skins %d   primitives %d", m.skinCount, (int)m.prims.size());
        ImGui::Text(T("动画 %d 个", "animations: %d"), (int)m.anims.size());
        if (animIndex >= 0 && animIndex < (int)m.anims.size()) {
            ImGui::TextWrapped("%s", m.anims[animIndex].name.c_str());
            ImGui::Text(T("时长 %.2f s，通道 %d 条", "%.2f s, %d channels"),
                        m.anims[animIndex].duration, (int)m.anims[animIndex].channels.size());
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s", T("左键拖动平移 / 右键拖动旋转 / 滚轮缩放",
                                   "LMB pan  RMB orbit  wheel zoom"));
        ImGui::TextDisabled("%s", T("空格 播放/暂停，R 重播，F 回到模型",
                                   "Space play/pause, R replay, F frame"));
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
int main(int argc, char** argv) {
    std::string modelPath;
    int animRequest = -1;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--anim" && i + 1 < argc) {
            animRequest = std::atoi(argv[++i]);
        } else if (!a.empty() && a[0] != '-' && modelPath.empty()) {
            modelPath = a;
        }
    }
    if (modelPath.empty()) modelPath = JoinPath(ExeDir(), "box.gltf");

    if (!glfwInit()) {
        std::fprintf(stderr, "cannot init GLFW\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_SAMPLES, 4);
    GLFWwindow* win = glfwCreateWindow(1100, 720, "glTF player", NULL, NULL);
    if (!win) {
        std::fprintf(stderr, "cannot create an OpenGL 2.1 window (driver too old?)\n");
        glfwTerminate();
        return 2;
    }
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);
    if (!gladLoadGL((GLADloadfunc)glfwGetProcAddress)) {
        std::fprintf(stderr, "cannot load OpenGL entry points\n");
        glfwTerminate();
        return 3;
    }
    std::printf("OpenGL %s / %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = NULL;                  // do not drop imgui.ini next to the exe
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    // Chinese labels when a CJK font is present, ASCII labels otherwise
    {
        const char* candidates[] = {
            "C:/Windows/Fonts/msyh.ttc", "C:/Windows/Fonts/msyh.ttf",
            "C:/Windows/Fonts/simhei.ttf", "C:/Windows/Fonts/simsun.ttc",
            "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
            "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc", NULL
        };
        for (int i = 0; candidates[i]; ++i) {
            FILE* f = std::fopen(candidates[i], "rb");
            if (!f) continue;
            std::fclose(f);
            ImFontConfig cfg;
            cfg.FontNo = 0;
            if (io.Fonts->AddFontFromFileTTF(candidates[i], 17.0f, &cfg,
                    io.Fonts->GetGlyphRangesChineseSimplifiedCommon()) != NULL) {
                g_cjk = true;
                break;
            }
        }
        if (!g_cjk) io.Fonts->AddFontDefault();
    }

    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(win, true);
    ImGui_ImplOpenGL2_Init();

    Model model;
    Timeline tl;
    OrbitCamera cam;
    FileDialog dlg;
    int animIndex = -1;
    std::string loadError;
    bool haveModel = false;

    // load the starting model (missing default is not fatal: the dialog can open one)
    {
        std::string err;
        if (model.Load(modelPath, err)) {
            haveModel = true;
            animIndex = (animRequest >= 0 && animRequest < (int)model.anims.size())
                        ? animRequest : model.PickDefaultAnimation();
            float dur = (animIndex >= 0) ? model.anims[animIndex].duration : 0.0f;
            tl.SetDuration(dur);
            tl.time = 0.0f;
            tl.playing = false;
            cam.Frame(model.center, model.radius);
            std::printf("loaded %s  (%s)\n", modelPath.c_str(), model.format.c_str());
            std::printf("nodes %d meshes %d materials %d animations %d\n",
                        model.nodeCount, model.meshCount, model.materialCount, (int)model.anims.size());
            for (size_t i = 0; i < model.anims.size(); ++i)
                std::printf("  anim[%d] %s  %.3f s  %d channels\n", (int)i,
                            model.anims[i].name.c_str(), model.anims[i].duration,
                            (int)model.anims[i].channels.size());
        } else {
            loadError = err;
            std::fprintf(stderr, "load failed: %s\n", err.c_str());
        }
    }

    double lastT = glfwGetTime();
    bool dragging = false;
    double lastClickT = 0.0;

    while (!glfwWindowShouldClose(win)) {
        glfwPollEvents();

        double now = glfwGetTime();
        float dt = (float)(now - lastT);
        lastT = now;
        if (dt > 0.1f) dt = 0.1f;
        if (dt < 0.0f) dt = 0.0f;

        // ---- camera / keyboard input first, so it can be swallowed by the UI
        bool uiWantsMouse = io.WantCaptureMouse;

        if (!uiWantsMouse) {
            if (glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
                double mx, my;
                glfwGetCursorPos(win, &mx, &my);
                static double pmx = 0, pmy = 0;
                static bool had = false;
                if (!had) { pmx = mx; pmy = my; had = true; }
                cam.Pan((float)(mx - pmx), (float)(my - pmy));
                pmx = mx; pmy = my;
                dragging = true;
            } else if (glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) {
                double mx, my;
                glfwGetCursorPos(win, &mx, &my);
                static double pmx2 = 0, pmy2 = 0;
                static bool had2 = false;
                if (!had2) { pmx2 = mx; pmy2 = my; had2 = true; }
                cam.Orbit((float)(mx - pmx2), (float)(my - pmy2));
                pmx2 = mx; pmy2 = my;
                dragging = true;
            } else {
                dragging = false;
            }
        }
        if (!io.WantCaptureMouse) {
            float wheel = io.MouseWheel;
            if (wheel != 0.0f) cam.Zoom(wheel);
        }

        if (!io.WantCaptureKeyboard) {
            if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) tl.Toggle();
            if (ImGui::IsKeyPressed(ImGuiKey_R, false)) tl.Replay();
            if (ImGui::IsKeyPressed(ImGuiKey_F, false)) cam.Frame(model.center, model.radius);
        }
        (void)dragging; (void)lastClickT;

        // ---- advance playback and pose the scene
        tl.Advance(dt);
        if (haveModel) model.PoseAndSkin(animIndex, tl.time);

        // ---- 3D
        int fbw = 0, fbh = 0;
        glfwGetFramebufferSize(win, &fbw, &fbh);
        if (fbw <= 0) fbw = 1;
        if (fbh <= 0) fbh = 1;
        glViewport(0, 0, fbw, fbh);
        glClearColor(0.10f, 0.11f, 0.13f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (haveModel) {
            Mat4 proj = Perspective(cam.fovY, (float)fbw / (float)fbh, 0.02f, 2000.0f);
            Mat4 view = cam.View();
            model.Draw(proj * view);
        }

        // ---- UI
        ImGui_ImplOpenGL2_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        if (haveModel) {
            DrawInfo(model, animIndex);
            if (model.anims.size() > 1) {
                ImGui::SetNextWindowPos(ImVec2(10, 300), ImGuiCond_FirstUseEver);
                ImGui::SetNextWindowSize(ImVec2(330, 0), ImGuiCond_FirstUseEver);
                if (ImGui::Begin(T("动画列表", "Clips"), NULL,
                                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
                    for (size_t i = 0; i < model.anims.size(); ++i) {
                        bool sel = ((int)i == animIndex);
                        std::string label = model.anims[i].name + "##a" + std::to_string((int)i);
                        if (ImGui::Selectable(label.c_str(), sel)) {
                            animIndex = (int)i;
                            tl.SetDuration(model.anims[i].duration);
                            tl.time = 0.0f;
                            tl.playing = true;
                        }
                    }
                }
                ImGui::End();
            }
        } else {
            ImGui::SetNextWindowPos(ImVec2(80, 120));
            if (ImGui::Begin(T("没有模型", "No model"), NULL,
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextWrapped("%s", modelPath.c_str());
                if (!loadError.empty()) ImGui::TextColored(ImVec4(1, 0.45f, 0.45f, 1), "%s", loadError.c_str());
                if (ImGui::Button(T("打开模型…", "Open a model..."))) dlg.Open(ExeDir());
            }
            ImGui::End();
        }

        bool wantOpen = false;
        DrawPlayBar(tl, wantOpen);
        if (wantOpen) dlg.Open(ExeDir());

        std::string chosen;
        if (dlg.Draw(chosen)) {
            std::string err;
            model.Release();
            if (model.Load(chosen, err)) {
                haveModel = true;
                modelPath = chosen;
                loadError.clear();
                animIndex = model.PickDefaultAnimation();
                tl.SetDuration(animIndex >= 0 ? model.anims[animIndex].duration : 0.0f);
                tl.time = 0.0f;
                tl.playing = true;
                cam.Frame(model.center, model.radius);
            } else {
                haveModel = false;
                loadError = err;
            }
        }

        ImGui::Render();
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(win);
    }

    model.Release();
    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}
