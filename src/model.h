// ---------------------------------------------------------------------------
//  model.h  -  glTF / GLB scene with node hierarchy, materials and animations
//  Rendering is OpenGL 2.1 + GLSL 1.20 so that it also runs on the drivers that
//  ship with Windows 7 era integrated graphics.  Skinning runs on the CPU.
// ---------------------------------------------------------------------------
#ifndef MODEL_H
#define MODEL_H

#include <string>
#include <vector>
#include "math3d.h"

struct Channel {
    int   node;                 // target node index
    int   path;                 // 0 translation, 1 rotation, 2 scale
    int   step;                 // 1 = STEP interpolation, 0 = LINEAR
    std::vector<float> times;   // keyframe times in seconds
    std::vector<float> values;  // 3 floats per key (T,S) or 4 (R)
    int   stride;               // 3 or 4
    int   kpv;                  // keys per value: 1 normal, 3 for CUBICSPLINE
};

struct Animation {
    std::string name;
    float duration;
    std::vector<Channel> channels;
    Animation() : duration(0.0f) {}
};

struct Primitive {
    unsigned int vbo;           // interleaved pos(3) nrm(3) uv(2)
    unsigned int ibo;
    int   indexCount;
    int   vertexCount;
    unsigned int texture;       // 0 = untextured
    float baseColor[4];
    bool  doubleSided;
    int   skin;                 // index into Model::skins, -1 when rigid
    // ---- keep a CPU copy of the rest pose, used by the CPU skinner ----
    std::vector<float> rest;    // vertexCount * 8 floats
    std::vector<float> joints;  // vertexCount * 4 joint indices
    std::vector<float> weights; // vertexCount * 4 weights
    Primitive() : vbo(0), ibo(0), indexCount(0), vertexCount(0), texture(0),
                  doubleSided(false), skin(-1) {
        baseColor[0] = baseColor[1] = baseColor[2] = baseColor[3] = 1.0f;
    }
};

struct Skin {
    std::vector<int>  joints;    // node index per joint
    std::vector<Mat4> invBind;   // inverse bind matrix per joint
};

struct DrawItem {
    int node;                   // node that owns the mesh
    int prim;                   // index into Model::prims
};

class Model {
public:
    Model();
    ~Model();

    bool Load(const std::string& path, std::string& error);

    // ---- info printed / shown in the UI ----
    std::string fileName;
    std::string format;         // "glTF (JSON text)" / "GLB (binary glTF)"
    unsigned long long fileSize;
    int nodeCount, meshCount, materialCount, skinCount;
    std::vector<std::string> meshNames;

    std::vector<Animation> anims;
    std::vector<DrawItem>  items;
    std::vector<Primitive> prims;
    std::vector<Skin>      skins;

    Vec3  center;               // bounding box centre of the whole rest pose
    float radius;               // bounding sphere radius, for the camera

    // Builds world matrices for the given animation at the given time.
    void PoseAndSkin(int animIndex, float time);

    // Draws everything with the already-posed matrices.
    void Draw(const Mat4& viewProj);

    // Animation selection: prefer a channel target named like "model.new"
    int PickDefaultAnimation() const;

    // Frees the GL objects and forgets the scene (used when another file is opened)
    void Release();

private:
    struct NodeRec {
        int parent;
        float t[3];
        float r[4];
        float s[3];
        int mesh;
    };
    std::vector<NodeRec> nodes;
    std::vector<Mat4>    world;   // posed world matrix per node
    std::vector<Mat4>    local;   // posed local matrix per node

    unsigned int prog;
    int uMVP, uModel, uNormalMat, uBaseColor, uTex, uHasTex, uLight1, uLight2;

    bool BuildProgram();
    unsigned int LoadTexture(const unsigned char* data, size_t size, int srgbHint);
    void ComputeBounds();
    void RestPose();
    void PoseBounds(Vec3& mn, Vec3& mx) const;

    // temporary buffers reused every frame
    std::vector<float> skinScratch;
    std::vector<Mat4>  palette;
};

#endif // MODEL_H
