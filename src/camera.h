// ---------------------------------------------------------------------------
//  camera.h  -  orbit camera: right drag = rotate, left drag = pan, wheel = zoom
// ---------------------------------------------------------------------------
#ifndef CAMERA_H
#define CAMERA_H

#include "math3d.h"

struct OrbitCamera {
    Vec3  target;
    float yaw;       // radians, around +Y
    float pitch;     // radians, clamped away from the poles
    float dist;
    float fovY;      // radians

    OrbitCamera() : target(0, 0, 0), yaw(0.6f), pitch(0.35f), dist(4.0f), fovY(0.6283f) {}

    Vec3 Eye() const {
        float cp = std::cos(pitch), sp = std::sin(pitch);
        Vec3 dir(cp * std::sin(yaw), sp, cp * std::cos(yaw));
        return target + dir * dist;
    }

    Mat4 View() const {
        return LookAt(Eye(), target, Vec3(0, 1, 0));
    }

    void Orbit(float dxPixels, float dyPixels) {
        yaw -= dxPixels * 0.008f;
        pitch += dyPixels * 0.008f;
        const float lim = 1.50f;
        if (pitch > lim) pitch = lim;
        if (pitch < -lim) pitch = -lim;
    }

    void Pan(float dxPixels, float dyPixels) {
        Mat4 v = View();
        // camera right / up are the first two rows of the rotation part
        Vec3 right(v.At(0, 0), v.At(0, 1), v.At(0, 2));
        Vec3 up(v.At(1, 0), v.At(1, 1), v.At(1, 2));
        float scale = dist * 0.0016f;
        target = target + right * (-dxPixels * scale) + up * (dyPixels * scale);
    }

    void Zoom(float steps) {
        float f = std::pow(0.88f, steps);
        dist *= f;
        if (dist < 0.02f) dist = 0.02f;
        if (dist > 5000.0f) dist = 5000.0f;
    }

    void Frame(const Vec3& center, float radius) {
        target = center;
        yaw = 0.6f;
        pitch = 0.35f;
        dist = radius * 2.8f;
        if (dist < 0.2f) dist = 0.2f;
    }
};

#endif // CAMERA_H
