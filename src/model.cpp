// ---------------------------------------------------------------------------
//  model.cpp  -  cgltf based loader, CPU skinner and OpenGL 2.1 renderer
// ---------------------------------------------------------------------------
#include "model.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fstream>

#include <glad/gl.h>
#include "cgltf/cgltf.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_PSD
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "stb/stb_image.h"

// ---------------------------------------------------------------------------
//  GLSL 1.20 shaders, embedded so the exe needs no data folder
// ---------------------------------------------------------------------------
static const char* kVertexShader =
    "#version 120\n"
    "attribute vec3 aPos;\n"
    "attribute vec3 aNrm;\n"
    "attribute vec2 aUV;\n"
    "uniform mat4 uMVP;\n"
    "uniform mat4 uModel;\n"
    "uniform mat3 uNormalMat;\n"
    "varying vec3 vNormal;\n"
    "varying vec2 vUV;\n"
    "varying vec3 vWorld;\n"
    "void main() {\n"
    "    vec4 wp = uModel * vec4(aPos, 1.0);\n"
    "    vWorld  = wp.xyz;\n"
    "    vNormal = uNormalMat * aNrm;\n"
    "    vUV     = aUV;\n"
    "    gl_Position = uMVP * vec4(aPos, 1.0);\n"
    "}\n";

static const char* kFragmentShader =
    "#version 120\n"
    "uniform sampler2D uTex;\n"
    "uniform vec4  uBaseColor;\n"
    "uniform float uHasTex;\n"
    "uniform vec3  uLight1;\n"
    "uniform vec3  uLight2;\n"
    "varying vec3 vNormal;\n"
    "varying vec2 vUV;\n"
    "varying vec3 vWorld;\n"
    "void main() {\n"
    "    vec4 base = uBaseColor;\n"
    "    if (uHasTex > 0.5) base *= texture2D(uTex, vUV);\n"
    "    vec3 n = normalize(vNormal);\n"
    "    if (!gl_FrontFacing) n = -n;\n"
    "    float d1 = max(dot(n, normalize(uLight1)), 0.0);\n"
    "    float d2 = max(dot(n, normalize(uLight2)), 0.0);\n"
    "    vec3 c = base.rgb * (0.30 + 0.62 * d1 + 0.26 * d2);\n"
    "    gl_FragColor = vec4(c, base.a);\n"
    "}\n";

static bool CompileShader(GLuint sh, const char* src) {
    GLint len = (GLint)std::strlen(src);
    glShaderSource(sh, 1, &src, &len);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        GLsizei n = 0;
        glGetShaderInfoLog(sh, sizeof(log), &n, log);
        std::fprintf(stderr, "shader error: %s\n", log);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
Model::Model()
    : fileSize(0), nodeCount(0), meshCount(0), materialCount(0), skinCount(0),
      radius(1.0f), prog(0),
      uMVP(-1), uModel(-1), uNormalMat(-1), uBaseColor(-1), uTex(-1),
      uHasTex(-1), uLight1(-1), uLight2(-1) {}

Model::~Model() { Release(); }

void Model::Release() {
    for (size_t i = 0; i < prims.size(); ++i) {
        if (prims[i].vbo) glDeleteBuffers(1, &prims[i].vbo);
        if (prims[i].ibo) glDeleteBuffers(1, &prims[i].ibo);
        if (prims[i].texture) glDeleteTextures(1, &prims[i].texture);
    }
    prims.clear();
    items.clear();
    anims.clear();
    skins.clear();
    if (prog) { glDeleteProgram(prog); prog = 0; }
}

bool Model::BuildProgram() {
    prog = glCreateProgram();
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    if (!CompileShader(vs, kVertexShader) || !CompileShader(fs, kFragmentShader)) return false;
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    // GLSL 1.20 has no layout qualifiers, bind by hand before linking.
    glBindAttribLocation(prog, 0, "aPos");
    glBindAttribLocation(prog, 1, "aNrm");
    glBindAttribLocation(prog, 2, "aUV");
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    glDeleteShader(vs);
    glDeleteShader(fs);
    if (!ok) {
        char log[1024];
        GLsizei n = 0;
        glGetProgramInfoLog(prog, sizeof(log), &n, log);
        std::fprintf(stderr, "link error: %s\n", log);
        return false;
    }
    uMVP = glGetUniformLocation(prog, "uMVP");
    uModel = glGetUniformLocation(prog, "uModel");
    uNormalMat = glGetUniformLocation(prog, "uNormalMat");
    uBaseColor = glGetUniformLocation(prog, "uBaseColor");
    uTex = glGetUniformLocation(prog, "uTex");
    uHasTex = glGetUniformLocation(prog, "uHasTex");
    uLight1 = glGetUniformLocation(prog, "uLight1");
    uLight2 = glGetUniformLocation(prog, "uLight2");
    return true;
}

// ---------------------------------------------------------------------------
//  data:image/png;base64,.... texture URIs
//  Blockbench and most browser oriented exporters inline the image this way,
//  cgltf keeps it as a string, so it has to be decoded here.
// ---------------------------------------------------------------------------
static int Base64Value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static bool Base64Decode(const char* src, size_t len, std::vector<unsigned char>& out) {
    out.clear();
    out.reserve(len * 3 / 4 + 4);
    int acc = 0, bits = 0;
    for (size_t i = 0; i < len; ++i) {
        char c = src[i];
        if (c == '=') break;
        int v = Base64Value(c);
        if (v < 0) continue;             // whitespace / new lines are skipped
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((unsigned char)((acc >> bits) & 0xFF));
        }
    }
    return !out.empty();
}

unsigned int Model::LoadTexture(const unsigned char* data, size_t size, int) {
    if (!data || size == 0) return 0;
    int w = 0, h = 0, comp = 0;
    stbi_set_flip_vertically_on_load(0);
    unsigned char* pixels = stbi_load_from_memory(data, (int)size, &w, &h, &comp, 4);
    if (!pixels) return 0;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    // small textures are almost always pixel art (16x16 Minecraft style), so
    // they stay sharp; big ones get bilinear filtering
    GLint filter = (w <= 128 && h <= 128) ? GL_NEAREST : GL_LINEAR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    stbi_image_free(pixels);
    return tex;
}

static std::string DirOf(const std::string& path) {
    size_t p = path.find_last_of("/\\");
    if (p == std::string::npos) return std::string(".");
    return path.substr(0, p);
}

bool Model::Load(const std::string& path, std::string& error) {
    fileName = path;

    // ---- file size + container format (independent of cgltf, purely informational)
    {
        std::ifstream in(path.c_str(), std::ios::binary);
        if (!in) {
            error = "cannot open the file: " + path;
            return false;
        }
        in.seekg(0, std::ios::end);
        fileSize = (unsigned long long)in.tellg();
        in.seekg(0, std::ios::beg);
        unsigned char head[4] = {0, 0, 0, 0};
        in.read((char*)head, 4);
        if (head[0] == 'g' && head[1] == 'l' && head[2] == 'T' && head[3] == 'F')
            format = "GLB (binary glTF)";
        else
            format = "glTF (JSON text)";
    }

    cgltf_options opt;
    std::memset(&opt, 0, sizeof(opt));
    cgltf_data* data = 0;
    cgltf_result res = cgltf_parse_file(&opt, path.c_str(), &data);
    if (res != cgltf_result_success) {
        error = "cgltf cannot parse this file (is it valid glTF 2.0?)";
        return false;
    }
    if (cgltf_load_buffers(&opt, data, path.c_str()) != cgltf_result_success) {
        error = "cannot load the .bin buffers (missing sidecar file?)";
        cgltf_free(data);
        return false;
    }
    if (!BuildProgram()) {
        error = "OpenGL shader compilation failed (driver too old?)";
        cgltf_free(data);
        return false;
    }

    nodeCount = (int)data->nodes_count;
    meshCount = (int)data->meshes_count;
    materialCount = (int)data->materials_count;
    skinCount = (int)data->skins_count;

    // ---- nodes
    nodes.resize(nodeCount);
    for (int i = 0; i < nodeCount; ++i) {
        const cgltf_node& n = data->nodes[i];
        NodeRec& r = nodes[i];
        r.parent = -1;
        r.mesh = -1;
        r.t[0] = r.t[1] = r.t[2] = 0.0f;
        r.r[0] = r.r[1] = r.r[2] = 0.0f;
        r.r[3] = 1.0f;
        r.s[0] = r.s[1] = r.s[2] = 1.0f;
        if (n.has_translation) { r.t[0] = n.translation[0]; r.t[1] = n.translation[1]; r.t[2] = n.translation[2]; }
        if (n.has_rotation) { r.r[0] = n.rotation[0]; r.r[1] = n.rotation[1]; r.r[2] = n.rotation[2]; r.r[3] = n.rotation[3]; }
        if (n.has_scale) { r.s[0] = n.scale[0]; r.s[1] = n.scale[1]; r.s[2] = n.scale[2]; }
        if (n.mesh) r.mesh = (int)(n.mesh - data->meshes);
    }
    for (int i = 0; i < nodeCount; ++i) {
        const cgltf_node& n = data->nodes[i];
        for (cgltf_size c = 0; c < n.children_count; ++c) {
            int child = (int)(n.children[c] - data->nodes);
            if (child >= 0 && child < nodeCount) nodes[child].parent = i;
        }
    }
    local.resize(nodeCount);
    world.resize(nodeCount);

    // ---- skins
    skins.resize(data->skins_count);
    for (cgltf_size s = 0; s < data->skins_count; ++s) {
        const cgltf_skin& sk = data->skins[s];
        Skin& out = skins[s];
        out.joints.resize(sk.joints_count);
        for (cgltf_size j = 0; j < sk.joints_count; ++j)
            out.joints[j] = (int)(sk.joints[j] - data->nodes);
        out.invBind.resize(sk.joints_count);
        for (cgltf_size j = 0; j < sk.joints_count; ++j) {
            Mat4 m;
            if (sk.inverse_bind_matrices && j < sk.inverse_bind_matrices->count) {
                float v[16];
                cgltf_accessor_read_float(sk.inverse_bind_matrices, j, v, 16);
                for (int k = 0; k < 16; ++k) m.m[k] = v[k];
            }
            out.invBind[j] = m;
        }
    }

    // ---- meshes / primitives
    meshNames.resize(meshCount);
    for (int mi = 0; mi < meshCount; ++mi) {
        const cgltf_mesh& mesh = data->meshes[mi];
        meshNames[mi] = mesh.name ? mesh.name : "(unnamed mesh)";
        for (cgltf_size pi = 0; pi < mesh.primitives_count; ++pi) {
            const cgltf_primitive& cp = mesh.primitives[pi];
            if (cp.type != cgltf_primitive_type_triangles) continue;

            const cgltf_accessor* pos = 0;
            const cgltf_accessor* nrm = 0;
            const cgltf_accessor* uv = 0;
            const cgltf_accessor* jnt = 0;
            const cgltf_accessor* wgt = 0;
            for (cgltf_size a = 0; a < cp.attributes_count; ++a) {
                const cgltf_attribute& at = cp.attributes[a];
                if (at.type == cgltf_attribute_type_position) pos = at.data;
                else if (at.type == cgltf_attribute_type_normal) nrm = at.data;
                else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) uv = at.data;
                else if (at.type == cgltf_attribute_type_joints && at.index == 0) jnt = at.data;
                else if (at.type == cgltf_attribute_type_weights && at.index == 0) wgt = at.data;
            }
            if (!pos) continue;

            Primitive prim;
            prim.vertexCount = (int)pos->count;
            prim.rest.resize((size_t)prim.vertexCount * 8);
            for (int v = 0; v < prim.vertexCount; ++v) {
                float p[3] = {0, 0, 0}, n[3] = {0, 1, 0}, t[2] = {0, 0};
                cgltf_accessor_read_float(pos, v, p, 3);
                if (nrm) cgltf_accessor_read_float(nrm, v, n, 3);
                if (uv) cgltf_accessor_read_float(uv, v, t, 2);
                float* dst = &prim.rest[(size_t)v * 8];
                dst[0] = p[0]; dst[1] = p[1]; dst[2] = p[2];
                dst[3] = n[0]; dst[4] = n[1]; dst[5] = n[2];
                dst[6] = t[0]; dst[7] = t[1];
            }

            // indices
            std::vector<unsigned int> idx;
            if (cp.indices) {
                idx.resize(cp.indices->count);
                for (cgltf_size i = 0; i < cp.indices->count; ++i)
                    idx[i] = (unsigned int)cgltf_accessor_read_index(cp.indices, i);
            } else {
                idx.resize(prim.vertexCount);
                for (int i = 0; i < prim.vertexCount; ++i) idx[i] = (unsigned int)i;
            }
            prim.indexCount = (int)idx.size();

            // material
            if (cp.material) {
                const cgltf_material& m = *cp.material;
                for (int k = 0; k < 4; ++k) prim.baseColor[k] = m.pbr_metallic_roughness.base_color_factor[k];
                prim.doubleSided = m.double_sided != 0;
                const cgltf_texture_view& tv = m.pbr_metallic_roughness.base_color_texture;
                if (tv.texture && tv.texture->image) {
                    const cgltf_image& img = *tv.texture->image;
                    if (img.buffer_view && img.buffer_view->buffer->data) {
                        const unsigned char* bytes =
                            (const unsigned char*)img.buffer_view->buffer->data + img.buffer_view->offset;
                        prim.texture = LoadTexture(bytes, img.buffer_view->size, 0);
                    } else if (img.uri && std::strncmp(img.uri, "data:", 5) == 0) {
                        // data:image/png;base64,....
                        const char* comma = std::strchr(img.uri, ',');
                        if (comma) {
                            std::vector<unsigned char> raw;
                            if (Base64Decode(comma + 1, std::strlen(comma + 1), raw))
                                prim.texture = LoadTexture(&raw[0], raw.size(), 0);
                        }
                    } else if (img.uri) {
                        std::string full = DirOf(path) + "/" + img.uri;
                        std::ifstream f(full.c_str(), std::ios::binary);
                        if (f) {
                            std::vector<unsigned char> buf((std::istreambuf_iterator<char>(f)),
                                                            std::istreambuf_iterator<char>());
                            if (!buf.empty()) prim.texture = LoadTexture(&buf[0], buf.size(), 0);
                        }
                    }
                }
            }

            // skinning attributes
            if (jnt && wgt) {
                prim.joints.resize((size_t)prim.vertexCount * 4);
                prim.weights.resize((size_t)prim.vertexCount * 4);
                for (int v = 0; v < prim.vertexCount; ++v) {
                    float j4[4] = {0, 0, 0, 0}, w4[4] = {0, 0, 0, 1};
                    cgltf_accessor_read_float(jnt, v, j4, 4);
                    cgltf_accessor_read_float(wgt, v, w4, 4);
                    float sum = 0.0f;
                    for (int k = 0; k < 4; ++k) {
                        prim.joints[(size_t)v * 4 + k] = j4[k];
                        prim.weights[(size_t)v * 4 + k] = w4[k];
                        sum += w4[k];
                    }
                    for (int k = 0; k < 4; ++k)
                        prim.weights[(size_t)v * 4 + k] = (sum > 1e-6f)
                            ? prim.weights[(size_t)v * 4 + k] / sum : (k == 0 ? 1.0f : 0.0f);
                }
            }

            // upload static buffers
            glGenBuffers(1, &prim.vbo);
            glBindBuffer(GL_ARRAY_BUFFER, prim.vbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(prim.rest.size() * sizeof(float)),
                         &prim.rest[0], GL_DYNAMIC_DRAW);
            glGenBuffers(1, &prim.ibo);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, prim.ibo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * sizeof(unsigned int)),
                         &idx[0], GL_STATIC_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

            prims.push_back(prim);

            DrawItem item;
            item.node = -1;
            item.prim = (int)prims.size() - 1;
            items.push_back(item);
        }
    }

    // ---- attach primitives to the nodes that reference them
    {
        // Grouped per mesh: primitives were appended mesh by mesh, so rebuild mapping.
        std::vector<int> meshFirstPrim(meshCount, -1);
        std::vector<int> meshPrimCount(meshCount, 0);
        int p = 0;
        for (int mi = 0; mi < meshCount; ++mi) {
            const cgltf_mesh& mesh = data->meshes[mi];
            meshFirstPrim[mi] = p;
            for (cgltf_size pi = 0; pi < mesh.primitives_count; ++pi) {
                if (mesh.primitives[pi].type != cgltf_primitive_type_triangles) continue;
                if (!mesh.primitives[pi].attributes_count) continue;
                ++p;
                ++meshPrimCount[mi];
            }
        }
        items.clear();
        for (int i = 0; i < nodeCount; ++i) {
            int mi = nodes[i].mesh;
            if (mi < 0 || mi >= meshCount) continue;
            for (int k = 0; k < meshPrimCount[mi]; ++k) {
                DrawItem it;
                it.node = i;
                it.prim = meshFirstPrim[mi] + k;
                items.push_back(it);
            }
            // skin of the owning node
            if (data->nodes[i].skin) {
                int sk = (int)(data->nodes[i].skin - data->skins);
                for (int k = 0; k < meshPrimCount[mi]; ++k)
                    prims[meshFirstPrim[mi] + k].skin = sk;
            }
        }
    }

    // ---- animations
    for (cgltf_size ai = 0; ai < data->animations_count; ++ai) {
        const cgltf_animation& ca = data->animations[ai];
        Animation an;
        an.name = ca.name ? ca.name : "(unnamed animation)";
        for (cgltf_size ci = 0; ci < ca.channels_count; ++ci) {
            const cgltf_animation_channel& cc = ca.channels[ci];
            if (!cc.target_node || !cc.sampler) continue;
            int node = (int)(cc.target_node - data->nodes);
            int path = -1;
            if (cc.target_path == cgltf_animation_path_type_translation) path = 0;
            else if (cc.target_path == cgltf_animation_path_type_rotation) path = 1;
            else if (cc.target_path == cgltf_animation_path_type_scale) path = 2;
            if (path < 0) continue;                     // morph weights are not supported
            const cgltf_accessor* inAcc = cc.sampler->input;
            const cgltf_accessor* outAcc = cc.sampler->output;
            if (!inAcc || !outAcc || inAcc->count == 0) continue;

            Channel ch;
            ch.node = node;
            ch.path = path;
            ch.stride = (path == 1) ? 4 : 3;
            ch.kpv = (cc.sampler->interpolation == cgltf_interpolation_type_cubic_spline) ? 3 : 1;
            ch.step = (cc.sampler->interpolation == cgltf_interpolation_type_step) ? 1 : 0;
            ch.times.resize(inAcc->count);
            for (cgltf_size i = 0; i < inAcc->count; ++i) {
                float t = 0.0f;
                cgltf_accessor_read_float(inAcc, i, &t, 1);
                ch.times[i] = t;
            }
            ch.values.resize(outAcc->count * ch.stride);
            for (cgltf_size i = 0; i < outAcc->count; ++i) {
                float v[4] = {0, 0, 0, 0};
                cgltf_accessor_read_float(outAcc, i, v, ch.stride);
                for (int k = 0; k < ch.stride; ++k)
                    ch.values[(size_t)i * ch.stride + k] = v[k];
            }
            float last = ch.times[ch.times.size() - 1];
            if (last > an.duration) an.duration = last;
            an.channels.push_back(ch);
        }
        anims.push_back(an);
    }

    ComputeBounds();
    cgltf_free(data);
    return true;
}

void Model::RestPose() {
    for (int i = 0; i < nodeCount; ++i) {
        Vec3 t(nodes[i].t[0], nodes[i].t[1], nodes[i].t[2]);
        Quat r(nodes[i].r[0], nodes[i].r[1], nodes[i].r[2], nodes[i].r[3]);
        Vec3 s(nodes[i].s[0], nodes[i].s[1], nodes[i].s[2]);
        local[i] = ComposeTRS(t, r, s);
    }
    std::vector<int> state(nodeCount, 0);
    for (int i = 0; i < nodeCount; ++i) {
        int chain[512];
        int n = 0;
        int cur = i;
        while (cur >= 0 && state[cur] == 0 && n < 512) {
            chain[n++] = cur;
            cur = nodes[cur].parent;
        }
        while (n > 0) {
            int idx = chain[--n];
            int par = nodes[idx].parent;
            world[idx] = (par >= 0 && state[par] == 1) ? world[par] * local[idx] : local[idx];
            state[idx] = 1;
        }
    }
}

void Model::PoseBounds(Vec3& mn, Vec3& mx) const {
    for (size_t it = 0; it < items.size(); ++it) {
        const Mat4& w = world[items[it].node];
        const Primitive& p = prims[items[it].prim];
        for (int v = 0; v < p.vertexCount; ++v) {
            Vec3 pos(p.rest[(size_t)v * 8], p.rest[(size_t)v * 8 + 1], p.rest[(size_t)v * 8 + 2]);
            Vec3 wp = TransformPoint(w, pos);
            if (wp.x < mn.x) mn.x = wp.x;
            if (wp.y < mn.y) mn.y = wp.y;
            if (wp.z < mn.z) mn.z = wp.z;
            if (wp.x > mx.x) mx.x = wp.x;
            if (wp.y > mx.y) mx.y = wp.y;
            if (wp.z > mx.z) mx.z = wp.z;
        }
    }
}

void Model::ComputeBounds() {
    Vec3 mn(1e30f, 1e30f, 1e30f), mx(-1e30f, -1e30f, -1e30f);
    RestPose();
    PoseBounds(mn, mx);

    // Walk a few frames of every clip so the camera also has room for the pose
    // that reaches furthest out (a lid swinging open, an arm raised, ...).
    const int samples = 12;
    for (size_t a = 0; a < anims.size() && a < 4; ++a) {
        float dur = anims[a].duration;
        if (dur <= 0.0f) continue;
        for (int i = 0; i <= samples; ++i) {
            PoseAndSkin((int)a, dur * (float)i / (float)samples);
            PoseBounds(mn, mx);
        }
    }
    RestPose();

    if (mn.x > mx.x) { mn = Vec3(-1, -1, -1); mx = Vec3(1, 1, 1); }
    center = (mn + mx) * 0.5f;
    Vec3 ext = mx - mn;
    radius = 0.5f * Length(ext);
    if (radius < 0.05f) radius = 0.05f;
}

int Model::PickDefaultAnimation() const {
    if (anims.empty()) return -1;
    // a name like "animation.model.new" wins, otherwise take the first clip
    for (size_t i = 0; i < anims.size(); ++i) {
        if (anims[i].name.find("model.new") != std::string::npos) return (int)i;
    }
    return 0;
}

void Model::PoseAndSkin(int animIndex, float time) {
    // 1) local = base TRS, then overwrite the targeted channels
    for (int i = 0; i < nodeCount; ++i) {
        float t[3] = {nodes[i].t[0], nodes[i].t[1], nodes[i].t[2]};
        float r[4] = {nodes[i].r[0], nodes[i].r[1], nodes[i].r[2], nodes[i].r[3]};
        float s[3] = {nodes[i].s[0], nodes[i].s[1], nodes[i].s[2]};

        if (animIndex >= 0 && animIndex < (int)anims.size()) {
            const Animation& an = anims[animIndex];
            for (size_t c = 0; c < an.channels.size(); ++c) {
                const Channel& ch = an.channels[c];
                if (ch.node != i) continue;
                const int count = (int)ch.times.size();
                if (count == 0) continue;
                float tt = time;
                if (tt < ch.times[0]) tt = ch.times[0];
                if (tt > ch.times[count - 1]) tt = ch.times[count - 1];
                int k = 0;
                while (k + 1 < count && ch.times[k + 1] <= tt) ++k;

                float a[4] = {0, 0, 0, 1}, b[4] = {0, 0, 0, 1};
                const int base0 = (k * ch.kpv + (ch.kpv == 3 ? 1 : 0)) * ch.stride;
                for (int q = 0; q < ch.stride; ++q) a[q] = ch.values[base0 + q];
                int k2 = (k + 1 < count) ? k + 1 : k;
                const int base1 = (k2 * ch.kpv + (ch.kpv == 3 ? 1 : 0)) * ch.stride;
                for (int q = 0; q < ch.stride; ++q) b[q] = ch.values[base1 + q];

                float f = 0.0f;
                if (k + 1 < count && ch.times[k2] > ch.times[k])
                    f = (tt - ch.times[k]) / (ch.times[k2] - ch.times[k]);
                if (ch.step) f = 0.0f;

                if (ch.path == 1) {
                    Quat qa(a[0], a[1], a[2], a[3]);
                    Quat qb(b[0], b[1], b[2], b[3]);
                    Quat q = Slerp(qa, qb, f);
                    r[0] = q.x; r[1] = q.y; r[2] = q.z; r[3] = q.w;
                } else {
                    float* dst = (ch.path == 0) ? t : s;
                    for (int q = 0; q < 3; ++q) dst[q] = a[q] + (b[q] - a[q]) * f;
                }
            }
        }
        local[i] = ComposeTRS(Vec3(t[0], t[1], t[2]), Quat(r[0], r[1], r[2], r[3]),
                              Vec3(s[0], s[1], s[2]));
    }

    // 2) world matrices, parents before children
    std::vector<int> state(nodeCount, 0);
    for (int i = 0; i < nodeCount; ++i) {
        int chain[512];
        int n = 0;
        int cur = i;
        while (cur >= 0 && state[cur] == 0 && n < 512) {
            chain[n++] = cur;
            cur = nodes[cur].parent;
        }
        while (n > 0) {
            int idx = chain[--n];
            int par = nodes[idx].parent;
            world[idx] = (par >= 0 && state[par] == 1) ? world[par] * local[idx] : local[idx];
            state[idx] = 1;
        }
    }
}

void Model::Draw(const Mat4& viewProj) {
    if (!prog) return;
    glUseProgram(prog);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);

    float light1[3] = {0.45f, 0.80f, 0.55f};
    float light2[3] = {-0.55f, 0.35f, -0.45f};
    glUniform3fv(uLight1, 1, light1);
    glUniform3fv(uLight2, 1, light2);
    glUniform1i(uTex, 0);

    for (size_t it = 0; it < items.size(); ++it) {
        Primitive& p = prims[items[it].prim];
        if (p.indexCount == 0) continue;
        Mat4 modelMat = world[items[it].node];

        bool skinned = (p.skin >= 0 && p.skin < (int)skins.size());
        if (skinned) {
            const Skin& sk = skins[p.skin];
            size_t jc = sk.joints.size();
            palette.resize(jc);
            Mat4 invMesh = Inverse(modelMat);
            for (size_t j = 0; j < jc; ++j) {
                int jn = sk.joints[j];
                Mat4 jw = (jn >= 0 && jn < nodeCount) ? world[jn] : Mat4();
                palette[j] = invMesh * (jw * sk.invBind[j]);
            }
            // CPU skinning: deform the rest vertices, push them back into the VBO
            skinScratch.assign(p.rest.size(), 0.0f);
            const int jc2 = (int)jc;
            for (int v = 0; v < p.vertexCount; ++v) {
                const float* src = &p.rest[(size_t)v * 8];
                float* dst = &skinScratch[(size_t)v * 8];
                Vec3 pos(src[0], src[1], src[2]);
                Vec3 nrm(src[3], src[4], src[5]);
                Vec3 outp(0, 0, 0), outn(0, 0, 0);
                for (int k = 0; k < 4; ++k) {
                    float w = p.weights[(size_t)v * 4 + k];
                    if (w <= 0.0f) continue;
                    int jj = (int)p.joints[(size_t)v * 4 + k];
                    if (jj < 0 || jj >= jc2) continue;
                    const Mat4& pm = palette[jj];
                    Vec3 tp = TransformPoint(pm, pos);
                    // rotate the normal with the same matrix (upper 3x3)
                    Vec3 tn(pm.At(0, 0) * nrm.x + pm.At(0, 1) * nrm.y + pm.At(0, 2) * nrm.z,
                            pm.At(1, 0) * nrm.x + pm.At(1, 1) * nrm.y + pm.At(1, 2) * nrm.z,
                            pm.At(2, 0) * nrm.x + pm.At(2, 1) * nrm.y + pm.At(2, 2) * nrm.z);
                    outp = outp + tp * w;
                    outn = outn + tn * w;
                }
                outn = Normalize(outn);
                dst[0] = outp.x; dst[1] = outp.y; dst[2] = outp.z;
                dst[3] = outn.x; dst[4] = outn.y; dst[5] = outn.z;
                dst[6] = src[6]; dst[7] = src[7];
            }
            glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
            glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(skinScratch.size() * sizeof(float)),
                            &skinScratch[0]);
        } else {
            glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
        }

        float nm[9];
        NormalMatrix(modelMat, nm);
        Mat4 mvp = viewProj * modelMat;
        glUniformMatrix4fv(uMVP, 1, GL_FALSE, mvp.m);
        glUniformMatrix4fv(uModel, 1, GL_FALSE, modelMat.m);
        glUniformMatrix3fv(uNormalMat, 1, GL_FALSE, nm);
        glUniform4fv(uBaseColor, 1, p.baseColor);
        glUniform1f(uHasTex, p.texture ? 1.0f : 0.0f);
        if (p.texture) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, p.texture);
        }

        const GLsizei stride = 8 * sizeof(float);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(3 * sizeof(float)));
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);
        glDrawElements(GL_TRIANGLES, p.indexCount, GL_UNSIGNED_INT, 0);
    }

    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
    glUseProgram(0);
}
