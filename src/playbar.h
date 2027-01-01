// ---------------------------------------------------------------------------
//  playbar.h  -  the bottom playback bar (drawn with ImGui primitives, no glyphs)
//  Kept free of GLFW / GL so it can be driven by a headless test as well.
// ---------------------------------------------------------------------------
#ifndef PLAYBAR_H
#define PLAYBAR_H

#include <cstdio>
#include "imgui/imgui.h"
#include "ui_strings.h"
#include "timeline.h"

// Layout constants, also used by the headless test in tools/.
static const float kPlayBarHeight  = 76.0f;   // px at the bottom of the client area
static const float kPlayBarPadding = 8.0f;
static const float kTrackTopOffset = 38.0f;   // from the top of the padded content
static const float kTrackHeight    = 16.0f;

// ---------------------------------------------------------------------------
//  playback bar
// ---------------------------------------------------------------------------
static inline void DrawPlayBar(Timeline& tl, bool& requestOpen) {
    ImGuiIO& io = ImGui::GetIO();
    const float barH = kPlayBarHeight;
    ImGui::SetNextWindowPos(ImVec2(0, io.DisplaySize.y - barH));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, barH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, kPlayBarPadding));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoBringToFrontOnFocus;
    if (ImGui::Begin("##playbar", NULL, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 start = ImGui::GetCursorScreenPos();

        // ---- play / pause (drawn, so no font glyph is needed)
        ImVec2 btnPos = ImVec2(start.x, start.y + 6);
        ImGui::SetCursorScreenPos(btnPos);
        ImGui::InvisibleButton("##playbtn", ImVec2(34, 30));
        if (ImGui::IsItemClicked() || ImGui::IsItemActivated()) tl.Toggle();
        bool hov = ImGui::IsItemHovered();
        dl->AddRectFilled(btnPos, ImVec2(btnPos.x + 34, btnPos.y + 30),
                          hov ? IM_COL32(90, 110, 150, 255) : IM_COL32(58, 70, 92, 255), 6.0f);
        ImU32 iconCol = IM_COL32(235, 240, 250, 255);
        if (tl.playing) {
            dl->AddRectFilled(ImVec2(btnPos.x + 11, btnPos.y + 8), ImVec2(btnPos.x + 15, btnPos.y + 22), iconCol);
            dl->AddRectFilled(ImVec2(btnPos.x + 19, btnPos.y + 8), ImVec2(btnPos.x + 23, btnPos.y + 22), iconCol);
        } else {
            dl->AddTriangleFilled(ImVec2(btnPos.x + 10, btnPos.y + 7),
                                  ImVec2(btnPos.x + 10, btnPos.y + 23),
                                  ImVec2(btnPos.x + 24, btnPos.y + 15), iconCol);
        }

        // ---- replay
        ImVec2 rbPos = ImVec2(btnPos.x + 42, btnPos.y);
        ImGui::SetCursorScreenPos(rbPos);
        ImGui::InvisibleButton("##replaybtn", ImVec2(34, 30));
        if (ImGui::IsItemClicked() || ImGui::IsItemActivated()) tl.Replay();
        bool hov2 = ImGui::IsItemHovered();
        dl->AddRectFilled(rbPos, ImVec2(rbPos.x + 34, rbPos.y + 30),
                          hov2 ? IM_COL32(90, 110, 150, 255) : IM_COL32(58, 70, 92, 255), 6.0f);
        dl->AddRectFilled(ImVec2(rbPos.x + 6, rbPos.y + 8), ImVec2(rbPos.x + 10, rbPos.y + 22), iconCol);
        dl->AddTriangleFilled(ImVec2(rbPos.x + 10, rbPos.y + 8),
                              ImVec2(rbPos.x + 10, rbPos.y + 22),
                              ImVec2(rbPos.x + 24, rbPos.y + 15), iconCol);

        // ---- time label
        char tbuf[96];
        std::snprintf(tbuf, sizeof(tbuf), "%6.2f / %6.2f s", tl.time, tl.duration);
        ImGui::SetCursorScreenPos(ImVec2(rbPos.x + 48, rbPos.y + 7));
        ImGui::TextUnformatted(tbuf);

        // ---- "open" button on the right side
        const float openW = 104.0f;
        ImGui::SetCursorScreenPos(ImVec2(io.DisplaySize.x - openW - 12, rbPos.y));
        if (ImGui::Button(T("打开模型", "Open"), ImVec2(openW, 30))) requestOpen = true;

        // ---- scrubbable track
        const float trackX = 12.0f;
        const float trackW = io.DisplaySize.x - 24.0f;
        const float trackY = start.y + kTrackTopOffset;
        const float trackH = kTrackHeight;
        ImGui::SetCursorScreenPos(ImVec2(trackX, trackY));
        ImGui::InvisibleButton("##track", ImVec2(trackW, trackH));

        ImU32 trackBob = IM_COL32(48, 54, 66, 255);
        dl->AddRectFilled(ImVec2(trackX, trackY + 5), ImVec2(trackX + trackW, trackY + 11), trackBob, 3.0f);

        if (ImGui::IsItemActive() && tl.duration > 0.0f) {
            float mx = io.MousePos.x;
            float rel = (mx - trackX) / (trackW > 1.0f ? trackW : 1.0f);
            if (rel < 0.0f) rel = 0.0f;
            if (rel > 1.0f) rel = 1.0f;
            tl.Seek(rel * tl.duration);
        }

        float px = trackX + trackW * tl.Progress();
        dl->AddRectFilled(ImVec2(trackX, trackY + 5), ImVec2(px, trackY + 11), IM_COL32(96, 160, 245, 255), 3.0f);
        dl->AddCircleFilled(ImVec2(px, trackY + 8), 6.0f, IM_COL32(220, 232, 250, 255));

        if (ImGui::IsItemHovered() && tl.duration > 0.0f) {
            float rel = (io.MousePos.x - trackX) / (trackW > 1.0f ? trackW : 1.0f);
            if (rel < 0.0f) rel = 0.0f;
            if (rel > 1.0f) rel = 1.0f;
            ImGui::SetTooltip("%.2f s", rel * tl.duration);
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}


#endif // PLAYBAR_H
