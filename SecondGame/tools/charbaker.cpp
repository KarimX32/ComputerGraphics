// CharBaker: Microsoft Rocketbox FBX (avatars, animals, animation clips) -> compact runtime files.
//
//   CharBaker info   <in.fbx>
//   CharBaker avatar <in.fbx> <outDir> <name> [--tex N] [--maxtris N]
//       -> outDir/name.dcs (skeleton + skinned mesh parts + materials) and 1K textures:
//          *_albedo.jpg (or .png with opacity in alpha), *_normal.jpg, *_orm.jpg (specular -> roughness)
//   CharBaker anim   <in.fbx> <out.dca> [--fps N] [--stack I]
//       -> one clip resampled at N fps (default 30): per-joint local rotations (all joints),
//          root translation, joint names (retargeted by name at runtime, like ozz's runtime skeleton).
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"
#include "ufbx/ufbx.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "gfx/dcs.h"
#include "meshoptimizer/meshoptimizer.h"

namespace fs = std::filesystem;

static ufbx_scene* loadFbx(const char* path) {
    ufbx_load_opts o = {};
    o.target_axes = ufbx_axes_right_handed_y_up;
    o.target_unit_meters = 1.0f;
    o.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
    o.geometry_transform_handling = UFBX_GEOMETRY_TRANSFORM_HANDLING_MODIFY_GEOMETRY;
    o.inherit_mode_handling = UFBX_INHERIT_MODE_HANDLING_COMPENSATE;
    o.generate_missing_normals = true;
    ufbx_error err;
    ufbx_scene* s = ufbx_load_file(path, &o, &err);
    if (!s) {
        char buf[512];
        ufbx_format_error(buf, sizeof buf, &err);
        std::printf("!! %s: %s\n", path, buf);
    }
    return s;
}

static std::string str(const ufbx_string& s) { return std::string(s.data, s.length); }

static int info(const char* path) {
    ufbx_scene* s = loadFbx(path);
    if (!s) return 1;
    std::printf("unit %.3f  fps %.1f  nodes %zu meshes %zu materials %zu skins %zu stacks %zu\n", s->settings.unit_meters,
                s->settings.frames_per_second, s->nodes.count, s->meshes.count, s->materials.count, s->skin_deformers.count,
                s->anim_stacks.count);
    for (size_t i = 0; i < s->nodes.count; ++i) {
        ufbx_node* n = s->nodes.data[i];
        ufbx_vec3 t = n->local_transform.translation;
        std::printf("  node %3zu d%d %-32s parent %-24s %s%s  t(%.3f %.3f %.3f) w(%.3f %.3f %.3f)\n", i, (int)n->node_depth, n->name.data,
                    n->parent ? n->parent->name.data : "-", n->bone ? "[bone]" : "", n->mesh ? "[mesh]" : "", t.x, t.y, t.z,
                    n->node_to_world.m03, n->node_to_world.m13, n->node_to_world.m23);
    }
    for (size_t i = 0; i < s->meshes.count; ++i) {
        ufbx_mesh* m = s->meshes.data[i];
        std::printf("  mesh %s verts %zu faces %zu tris %zu mats %zu skins %zu blend %zu\n", m->name.data, m->num_vertices, m->num_faces,
                    m->num_triangles, m->materials.count, m->skin_deformers.count, m->blend_deformers.count);
        for (size_t k = 0; k < m->skin_deformers.count; ++k)
            std::printf("     skin clusters %zu maxw %zu\n", m->skin_deformers.data[k]->clusters.count,
                        m->skin_deformers.data[k]->max_weights_per_vertex);
    }
    for (size_t i = 0; i < s->materials.count; ++i) {
        ufbx_material* m = s->materials.data[i];
        std::printf("  material %s\n", m->name.data);
        for (int k = 0; k < UFBX_MATERIAL_FBX_MAP_COUNT; ++k) {
            const ufbx_material_map& mp = m->fbx.maps[k];
            if (mp.texture) std::printf("     map %d tex %s\n", k, mp.texture->relative_filename.data);
        }
    }
    for (size_t i = 0; i < s->anim_stacks.count; ++i) {
        ufbx_anim_stack* a = s->anim_stacks.data[i];
        std::printf("  stack %s  %.3f .. %.3f  layers %zu\n", a->name.data, a->time_begin, a->time_end, a->layers.count);
    }
    ufbx_free_scene(s);
    return 0;
}

// ---------------------------------------------------------------------------------------------
// shared helpers
static const glm::quat kTurn = glm::angleAxis(3.14159265f, glm::vec3(0, 1, 0));  // Rocketbox faces +Z, the game -Z

static glm::mat4 toGlm(const ufbx_matrix& m) {
    glm::mat4 r(1.f);
    for (int c = 0; c < 4; ++c)
        for (int k = 0; k < 3; ++k) r[c][k] = (float)m.cols[c].v[k];
    return r;
}
static glm::vec3 toGlm(const ufbx_vec3& v) { return glm::vec3((float)v.x, (float)v.y, (float)v.z); }
static glm::quat toGlm(const ufbx_quat& q) { return glm::quat((float)q.w, (float)q.x, (float)q.y, (float)q.z); }

static bool isJointNode(const ufbx_node* n) {
    if (!n || !n->parent) return false;  // scene root
    std::string nm = str(n->name);
    if (nm.find("Footsteps") != std::string::npos) return false;
    if (n->mesh) return false;
    if (n->bone) return true;
    return nm.rfind("Bip01", 0) == 0;
}

// ---------------------------------------------------------------------------------------------
// textures
struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> px;  // RGBA8
};
static bool loadImage(const std::string& p, Image& im) {
    int n;
    uint8_t* d = stbi_load(p.c_str(), &im.w, &im.h, &n, 4);
    if (!d) return false;
    im.px.assign(d, d + (size_t)im.w * im.h * 4);
    stbi_image_free(d);
    return true;
}
static void halve(Image& im) {
    int w = std::max(1, im.w / 2), h = std::max(1, im.h / 2);
    std::vector<uint8_t> o((size_t)w * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < 4; ++c) {
                int s = 0;
                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx) s += im.px[((size_t)(y * 2 + dy) * im.w + (x * 2 + dx)) * 4 + c];
                o[((size_t)y * w + x) * 4 + c] = (uint8_t)((s + 2) / 4);
            }
    im.w = w;
    im.h = h;
    im.px.swap(o);
}
static bool writeImage(const std::string& p, Image im, int maxSize, bool alpha) {
    while (std::max(im.w, im.h) > maxSize) halve(im);
    if (alpha) return stbi_write_png(p.c_str(), im.w, im.h, 4, im.px.data(), im.w * 4) != 0;
    std::vector<uint8_t> rgb((size_t)im.w * im.h * 3);
    for (size_t k = 0; k < (size_t)im.w * im.h; ++k)
        for (int c = 0; c < 3; ++c) rgb[k * 3 + c] = im.px[k * 4 + c];
    return stbi_write_jpg(p.c_str(), im.w, im.h, 3, rgb.data(), 90) != 0;
}

// Find a texture referenced by the FBX (absolute paths from the authoring machine) next to it.
static std::string findTex(const ufbx_texture* t, const fs::path& fbxDir) {
    if (!t) return "";
    std::string rel = str(t->relative_filename);
    if (rel.empty()) rel = str(t->filename);
    std::replace(rel.begin(), rel.end(), '\\', '/');
    std::string base = rel.substr(rel.find_last_of('/') + 1);
    std::string lb = base;
    std::transform(lb.begin(), lb.end(), lb.begin(), ::tolower);
    for (const fs::path& d : {fbxDir, fbxDir / "Textures", fbxDir.parent_path() / "Textures", fbxDir.parent_path()}) {
        std::error_code ec;
        for (auto& e : fs::directory_iterator(d, ec)) {
            std::string fn = e.path().filename().string();
            std::transform(fn.begin(), fn.end(), fn.begin(), ::tolower);
            if (fn == lb) return e.path().string();
        }
    }
    std::printf("!! texture not found: %s\n", base.c_str());
    return "";
}

// ---------------------------------------------------------------------------------------------
struct Part {
    uint32_t mat = 0;
    std::vector<DcsVertex> v;
    std::vector<uint32_t> i;
};

static void computeTangents(Part& p) {
    std::vector<glm::vec3> t(p.v.size(), glm::vec3(0)), b(p.v.size(), glm::vec3(0));
    for (size_t k = 0; k + 2 < p.i.size(); k += 3) {
        DcsVertex* v[3] = {&p.v[p.i[k]], &p.v[p.i[k + 1]], &p.v[p.i[k + 2]]};
        glm::vec3 p0 = glm::make_vec3(v[0]->pos), p1 = glm::make_vec3(v[1]->pos), p2 = glm::make_vec3(v[2]->pos);
        glm::vec2 u0 = glm::make_vec2(v[0]->uv), u1 = glm::make_vec2(v[1]->uv), u2 = glm::make_vec2(v[2]->uv);
        glm::vec3 e1 = p1 - p0, e2 = p2 - p0;
        glm::vec2 d1 = u1 - u0, d2 = u2 - u0;
        float r = d1.x * d2.y - d2.x * d1.y;
        if (std::abs(r) < 1e-12f) continue;
        r = 1.f / r;
        glm::vec3 sd = (e1 * d2.y - e2 * d1.y) * r, td = (e2 * d1.x - e1 * d2.x) * r;
        for (int c = 0; c < 3; ++c) {
            t[p.i[k + c]] += sd;
            b[p.i[k + c]] += td;
        }
    }
    for (size_t k = 0; k < p.v.size(); ++k) {
        glm::vec3 n = glm::make_vec3(p.v[k].nrm);
        glm::vec3 tt = t[k] - n * glm::dot(n, t[k]);
        if (glm::dot(tt, tt) < 1e-12f) tt = std::abs(n.y) < 0.9f ? glm::cross(n, glm::vec3(0, 1, 0)) : glm::vec3(1, 0, 0);
        tt = glm::normalize(tt);
        float w = glm::dot(glm::cross(n, tt), b[k]) < 0 ? -1.f : 1.f;
        p.v[k].tan[0] = tt.x;
        p.v[k].tan[1] = tt.y;
        p.v[k].tan[2] = tt.z;
        p.v[k].tan[3] = w;
    }
}

static Part simplify(const Part& src, float ratio) {
    Part o = src;
    size_t target = (size_t)(src.i.size() * ratio) / 3 * 3;
    std::vector<uint32_t> out(src.i.size());
    float err = 0;
    size_t n = meshopt_simplify(out.data(), src.i.data(), src.i.size(), src.v[0].pos, src.v.size(), sizeof(DcsVertex), target, 0.05f, 0,
                                &err);
    out.resize(n);
    o.i = out;
    return o;
}

static int bakeAvatar(const char* in, const std::string& outDirS, const std::string& name, int texSize, float lod1) {
    ufbx_scene* s = loadFbx(in);
    if (!s) return 1;
    fs::path fbxDir = fs::path(in).parent_path(), outDir(outDirS);
    fs::create_directories(outDir);

    // ---- joints (parents before children) ----
    std::vector<ufbx_node*> nodes;
    for (size_t i = 0; i < s->nodes.count; ++i)
        if (isJointNode(s->nodes.data[i])) nodes.push_back(s->nodes.data[i]);
    std::stable_sort(nodes.begin(), nodes.end(), [](ufbx_node* a, ufbx_node* b) { return a->node_depth < b->node_depth; });
    std::map<const ufbx_node*, int> jointOf;
    for (size_t j = 0; j < nodes.size(); ++j) jointOf[nodes[j]] = (int)j;
    std::vector<DcsJoint> joints(nodes.size());
    std::vector<glm::mat4> bindModel(nodes.size());
    for (size_t j = 0; j < nodes.size(); ++j) {
        ufbx_node* n = nodes[j];
        DcsJoint& J = joints[j];
        std::memset(&J, 0, sizeof J);
        std::snprintf(J.name, sizeof J.name, "%s", n->name.data);
        auto pit = jointOf.find(n->parent);
        J.parent = pit != jointOf.end() ? pit->second : -1;
        glm::vec3 t = toGlm(n->local_transform.translation), sc = toGlm(n->local_transform.scale);
        glm::quat q = toGlm(n->local_transform.rotation);
        if (J.parent < 0) {  // root: turn the rig to face -Z
            t = kTurn * t;
            q = kTurn * q;
        }
        J.t[0] = t.x, J.t[1] = t.y, J.t[2] = t.z;
        J.r[0] = q.x, J.r[1] = q.y, J.r[2] = q.z, J.r[3] = q.w;
        J.s[0] = sc.x, J.s[1] = sc.y, J.s[2] = sc.z;
        bindModel[j] = glm::mat4_cast(kTurn) * toGlm(n->node_to_world);
    }
    // bind matrices from the skin clusters (fall back to the file's pose)
    std::vector<uint16_t> palette;
    std::map<int, int> slotOf;
    ufbx_mesh* mesh = nullptr;
    ufbx_node* meshNode = nullptr;
    for (size_t i = 0; i < s->nodes.count; ++i)
        if (s->nodes.data[i]->mesh && s->nodes.data[i]->mesh->skin_deformers.count) {
            meshNode = s->nodes.data[i];
            mesh = meshNode->mesh;
            break;
        }
    if (!mesh) {
        std::printf("!! no skinned mesh\n");
        return 1;
    }
    ufbx_skin_deformer* skin = mesh->skin_deformers.data[0];
    glm::mat4 geomToModel(1.f);
    float bindErr = 0;
    for (size_t c = 0; c < skin->clusters.count; ++c) {
        ufbx_skin_cluster* cl = skin->clusters.data[c];
        auto it = jointOf.find(cl->bone_node);
        if (it == jointOf.end()) {
            std::printf("!! cluster bone %s is not a joint\n", cl->bone_node ? cl->bone_node->name.data : "?");
            continue;
        }
        glm::mat4 b2w = glm::mat4_cast(kTurn) * toGlm(cl->bind_to_world);
        glm::mat4 g2m = b2w * toGlm(cl->geometry_to_bone);
        if (c == 0) geomToModel = g2m;
        for (int a = 0; a < 4; ++a)
            for (int k = 0; k < 4; ++k) bindErr = std::max(bindErr, std::abs(g2m[a][k] - geomToModel[a][k]));
        bindModel[it->second] = b2w;
        slotOf[it->second] = (int)palette.size();
        palette.push_back((uint16_t)it->second);
    }
    std::printf("joints %zu palette %zu  bind consistency %.5f\n", joints.size(), palette.size(), bindErr);
    if (palette.size() > (size_t)kDcsMaxPalette) std::printf("!! palette too large\n");
    for (size_t j = 0; j < joints.size(); ++j) {
        glm::mat4 ib = glm::inverse(bindModel[j]);
        std::memcpy(joints[j].invBind, &ib[0][0], 64);
    }
    // compare rest pose (from locals) with bind pose for the record
    {
        std::vector<glm::mat4> rest(joints.size());
        float maxd = 0;
        for (size_t j = 0; j < joints.size(); ++j) {
            const DcsJoint& J = joints[j];
            glm::mat4 L = glm::translate(glm::mat4(1), glm::make_vec3(J.t)) * glm::mat4_cast(glm::quat(J.r[3], J.r[0], J.r[1], J.r[2])) *
                          glm::scale(glm::mat4(1), glm::make_vec3(J.s));
            rest[j] = J.parent >= 0 ? rest[J.parent] * L : L;
            maxd = std::max(maxd, glm::length(glm::vec3(rest[j][3]) - glm::vec3(bindModel[j][3])));
        }
        std::printf("rest vs bind max joint offset %.4f m\n", maxd);
    }

    // ---- materials + textures ----
    std::vector<DcmMaterial> mats;
    for (size_t m = 0; m < mesh->materials.count; ++m) {
        ufbx_material* um = mesh->materials.data[m];
        DcmMaterial dm;
        std::memset(&dm, 0, sizeof dm);
        dm.color[0] = dm.color[1] = dm.color[2] = dm.color[3] = 1.f;
        dm.rough = 0.6f;
        std::string mname = str(um->name);
        std::string lname = mname;
        std::transform(lname.begin(), lname.end(), lname.begin(), ::tolower);
        bool opacity = lname.find("opacity") != std::string::npos || um->fbx.transparency_color.texture != nullptr;
        std::string colP = findTex(um->fbx.diffuse_color.texture, fbxDir);
        std::string nrmP = findTex(um->fbx.normal_map.texture ? um->fbx.normal_map.texture : um->fbx.bump.texture, fbxDir);
        std::string spcP = findTex(um->fbx.specular_color.texture, fbxDir);
        std::string tag = name + "_" + std::to_string(m);
        Image col;
        if (!colP.empty() && loadImage(colP, col)) {
            if (opacity) {
                // hair cards / eyelashes: alpha-tested; bleed colour into transparent texels so mips don't halo
                std::string trP = findTex(um->fbx.transparency_color.texture, fbxDir);
                Image tr;
                if (!trP.empty() && trP != colP && loadImage(trP, tr) && tr.w == col.w && tr.h == col.h)
                    for (size_t k = 0; k < (size_t)col.w * col.h; ++k) col.px[k * 4 + 3] = tr.px[k * 4 + 3];
                std::snprintf(dm.albedo, sizeof dm.albedo, "%s_albedo.png", tag.c_str());
                writeImage((outDir / dm.albedo).string(), col, std::min(texSize, 1024), true);
                dm.flags |= DCM_ALPHA | DCM_TWOSIDED;
            } else {
                std::snprintf(dm.albedo, sizeof dm.albedo, "%s_albedo.jpg", tag.c_str());
                writeImage((outDir / dm.albedo).string(), col, texSize, false);
            }
        }
        Image nm;
        if (!nrmP.empty() && loadImage(nrmP, nm)) {
            std::snprintf(dm.normal, sizeof dm.normal, "%s_normal.jpg", tag.c_str());
            writeImage((outDir / dm.normal).string(), nm, texSize, false);
        }
        Image sp;
        if (!spcP.empty() && loadImage(spcP, sp)) {
            // Rocketbox specular level -> roughness: shiny (eyes, lips, leather) -> smooth, matte cloth -> rough.
            double sum = 0;
            for (size_t k = 0; k < (size_t)sp.w * sp.h; ++k) {
                uint8_t* p = &sp.px[k * 4];
                float spec = (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.f;
                sum += spec;
                float rough = std::clamp(0.92f - std::pow(spec, 0.6f) * 0.75f, 0.22f, 0.95f);
                p[0] = 255;
                p[1] = (uint8_t)(rough * 255.f + 0.5f);
                p[2] = 0;
            }
            std::printf("  %s: mean specular %.3f\n", mname.c_str(), sum / ((double)sp.w * sp.h));
            std::snprintf(dm.orm, sizeof dm.orm, "%s_orm.jpg", tag.c_str());
            writeImage((outDir / dm.orm).string(), sp, std::min(texSize, 512), false);
        }
        if (lname.find("head") != std::string::npos) dm.flags |= 16;  // skin (subsurface hint)
        std::printf("  material %zu %s%s  albedo %s\n", m, mname.c_str(), opacity ? " [alpha]" : "", dm.albedo);
        mats.push_back(dm);
    }
    if (mats.empty()) mats.push_back(DcmMaterial{});

    // ---- mesh parts (one per material) ----
    glm::mat3 nrmM = glm::transpose(glm::inverse(glm::mat3(geomToModel)));
    std::vector<Part> parts(mats.size());
    for (size_t m = 0; m < parts.size(); ++m) parts[m].mat = (uint32_t)m;
    std::vector<uint32_t> tri(mesh->max_face_triangles * 3);
    for (size_t f = 0; f < mesh->num_faces; ++f) {
        ufbx_face face = mesh->faces.data[f];
        uint32_t nt = ufbx_triangulate_face(tri.data(), tri.size(), mesh, face);
        uint32_t mi = mesh->face_material.count ? mesh->face_material.data[f] : 0;
        if (mi >= parts.size()) mi = 0;
        Part& P = parts[mi];
        for (uint32_t k = 0; k < nt * 3; ++k) {
            uint32_t ix = tri[k];
            DcsVertex v;
            std::memset(&v, 0, sizeof v);
            glm::vec3 p = glm::vec3(geomToModel * glm::vec4(toGlm(ufbx_get_vertex_vec3(&mesh->vertex_position, ix)), 1));
            glm::vec3 n = glm::normalize(nrmM * toGlm(ufbx_get_vertex_vec3(&mesh->vertex_normal, ix)));
            v.pos[0] = p.x, v.pos[1] = p.y, v.pos[2] = p.z;
            v.nrm[0] = n.x, v.nrm[1] = n.y, v.nrm[2] = n.z;
            if (mesh->vertex_uv.exists) {
                ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, ix);
                v.uv[0] = (float)uv.x;
                v.uv[1] = 1.f - (float)uv.y;
            }
            uint32_t vi = mesh->vertex_indices.data[ix];
            const ufbx_skin_vertex& sv = skin->vertices.data[vi];
            float wsum = 0;
            for (uint32_t w = 0; w < std::min<uint32_t>(sv.num_weights, 4); ++w) {
                const ufbx_skin_weight& sw = skin->weights.data[sv.weight_begin + w];
                ufbx_skin_cluster* cl = skin->clusters.data[sw.cluster_index];
                auto jt = jointOf.find(cl->bone_node);
                if (jt == jointOf.end()) continue;
                v.joints[w] = (uint8_t)slotOf[jt->second];
                v.weights[w] = (float)sw.weight;
                wsum += (float)sw.weight;
            }
            if (wsum > 0)
                for (float& w : v.weights) w /= wsum;
            else
                v.weights[0] = 1.f;
            P.v.push_back(v);
        }
    }
    std::vector<Part> lod0;
    glm::vec3 bmin(1e9f), bmax(-1e9f);
    for (Part& P : parts) {
        if (P.v.empty()) continue;
        // weld identical corners
        Part Q;
        Q.mat = P.mat;
        std::map<std::string, uint32_t> seen;
        for (const DcsVertex& v : P.v) {
            std::string key((const char*)&v, sizeof v);
            auto it = seen.find(key);
            if (it == seen.end()) {
                it = seen.emplace(key, (uint32_t)Q.v.size()).first;
                Q.v.push_back(v);
            }
            Q.i.push_back(it->second);
        }
        computeTangents(Q);
        for (auto& v : Q.v) {
            bmin = glm::min(bmin, glm::make_vec3(v.pos));
            bmax = glm::max(bmax, glm::make_vec3(v.pos));
        }
        lod0.push_back(std::move(Q));
    }
    std::vector<std::vector<Part>> lods{lod0};
    if (lod1 > 0 && lod1 < 1) {
        std::vector<Part> l1;
        for (const Part& P : lod0) {
            // alpha cards (eyelashes, hair strands) vanish at distance; keep the opaque shell
            if (mats[P.mat].flags & DCM_ALPHA) {
                l1.push_back(simplify(P, 0.5f));
                continue;
            }
            l1.push_back(simplify(P, lod1));
        }
        lods.push_back(l1);
    }
    // ---- write ----
    fs::path outFile = outDir / (name + ".dcs");
    FILE* f = std::fopen(outFile.string().c_str(), "wb");
    if (!f) return 1;
    std::fwrite("DCS1", 1, 4, f);
    uint32_t u = kDcsVersion;
    std::fwrite(&u, 4, 1, f);
    u = (uint32_t)joints.size();
    std::fwrite(&u, 4, 1, f);
    std::fwrite(joints.data(), sizeof(DcsJoint), joints.size(), f);
    u = (uint32_t)palette.size();
    std::fwrite(&u, 4, 1, f);
    std::fwrite(palette.data(), 2, palette.size(), f);
    u = (uint32_t)mats.size();
    std::fwrite(&u, 4, 1, f);
    std::fwrite(mats.data(), sizeof(DcmMaterial), mats.size(), f);
    u = (uint32_t)lods.size();
    std::fwrite(&u, 4, 1, f);
    for (auto& L : lods) {
        u = (uint32_t)L.size();
        std::fwrite(&u, 4, 1, f);
        size_t tris = 0;
        for (auto& P : L) {
            uint32_t h[3] = {P.mat, (uint32_t)P.v.size(), (uint32_t)P.i.size()};
            std::fwrite(h, 4, 3, f);
            std::fwrite(P.v.data(), sizeof(DcsVertex), P.v.size(), f);
            std::fwrite(P.i.data(), 4, P.i.size(), f);
            tris += P.i.size() / 3;
        }
        std::printf("  LOD tris %zu\n", tris);
    }
    std::fwrite(&bmin, 4, 3, f);
    std::fwrite(&bmax, 4, 3, f);
    std::fclose(f);
    std::printf("[%s] bounds (%.2f %.2f %.2f)..(%.2f %.2f %.2f)\n", name.c_str(), bmin.x, bmin.y, bmin.z, bmax.x, bmax.y, bmax.z);
    ufbx_free_scene(s);
    return 0;
}

// ---------------------------------------------------------------------------------------------
static int bakeAnim(const char* in, const char* out, float fps, int stackIdx) {
    ufbx_scene* s = loadFbx(in);
    if (!s) return 1;
    if (s->anim_stacks.count == 0) {
        std::printf("!! no animation in %s\n", in);
        return 1;
    }
    ufbx_anim_stack* st = s->anim_stacks.data[std::min<size_t>(stackIdx, s->anim_stacks.count - 1)];
    double t0 = st->time_begin, t1 = st->time_end;
    float dur = (float)(t1 - t0);
    int frames = std::max(2, (int)std::lround(dur * fps) + 1);
    std::vector<ufbx_node*> nodes;
    for (size_t i = 0; i < s->nodes.count; ++i)
        if (isJointNode(s->nodes.data[i])) nodes.push_back(s->nodes.data[i]);
    std::stable_sort(nodes.begin(), nodes.end(), [](ufbx_node* a, ufbx_node* b) { return a->node_depth < b->node_depth; });
    size_t J = nodes.size();
    std::vector<glm::quat> R((size_t)frames * J);
    std::vector<glm::vec3> T((size_t)frames * J);
    for (int fr = 0; fr < frames; ++fr) {
        double t = t0 + std::min((double)fr / fps, (double)dur);
        for (size_t j = 0; j < J; ++j) {
            ufbx_transform x = ufbx_evaluate_transform(st->anim, nodes[j], t);
            glm::quat q = toGlm(x.rotation);
            glm::vec3 p = toGlm(x.translation);
            bool root = nodes[j]->parent == nullptr || !isJointNode(nodes[j]->parent);
            if (root) {
                q = kTurn * q;
                p = kTurn * p;
            }
            q = glm::normalize(q);
            if (fr > 0 && glm::dot(q, R[(size_t)(fr - 1) * J + j]) < 0) q = -q;  // hemisphere continuity
            R[(size_t)fr * J + j] = q;
            T[(size_t)fr * J + j] = p;
        }
    }
    // root motion: remove the average horizontal velocity of the root (clips play in place)
    glm::vec3 rootSpeed(0);
    if (dur > 0.05f) {
        glm::vec3 d = T[(size_t)(frames - 1) * J] - T[0];
        rootSpeed = glm::vec3(d.x, 0, d.z) / dur;
        for (int fr = 0; fr < frames; ++fr) {
            float t = std::min((float)fr / fps, dur);
            T[(size_t)fr * J] -= rootSpeed * t;
        }
    }
    float refHip = (float)nodes[0]->local_transform.translation.y;
    std::vector<uint8_t> hasT(J, 0);
    for (size_t j = 0; j < J; ++j) {
        if (j == 0) {
            hasT[j] = 1;
            continue;
        }
        float maxd = 0;
        for (int fr = 1; fr < frames; ++fr) maxd = std::max(maxd, glm::length(T[(size_t)fr * J + j] - T[j]));
        hasT[j] = maxd > 0.002f;
    }
    FILE* f = std::fopen(out, "wb");
    if (!f) return 1;
    std::fwrite("DCA1", 1, 4, f);
    uint32_t u = kDcaVersion;
    std::fwrite(&u, 4, 1, f);
    u = (uint32_t)J;
    std::fwrite(&u, 4, 1, f);
    u = (uint32_t)frames;
    std::fwrite(&u, 4, 1, f);
    std::fwrite(&fps, 4, 1, f);
    std::fwrite(&dur, 4, 1, f);
    std::fwrite(&rootSpeed, 4, 3, f);
    std::fwrite(&refHip, 4, 1, f);
    for (size_t j = 0; j < J; ++j) {
        char nm[48] = {};
        std::snprintf(nm, sizeof nm, "%s", nodes[j]->name.data);
        std::fwrite(nm, 1, 48, f);
    }
    std::fwrite(hasT.data(), 1, J, f);
    int nT = 0;
    for (int fr = 0; fr < frames; ++fr) {
        for (size_t j = 0; j < J; ++j) {
            glm::quat q = R[(size_t)fr * J + j];
            int16_t qi[4] = {(int16_t)std::lround(q.x * 32767.f), (int16_t)std::lround(q.y * 32767.f), (int16_t)std::lround(q.z * 32767.f),
                             (int16_t)std::lround(q.w * 32767.f)};
            std::fwrite(qi, 2, 4, f);
        }
        nT = 0;
        for (size_t j = 0; j < J; ++j)
            if (hasT[j]) {
                std::fwrite(&T[(size_t)fr * J + j], 4, 3, f);
                ++nT;
            }
    }
    std::fclose(f);
    std::printf("%s: %d joints, %d frames (%.2fs), %d translated, root speed %.2f m/s, hip %.3f\n", out, (int)J, frames, dur, nT,
                glm::length(rootSpeed), refHip);
    ufbx_free_scene(s);
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 3 && !std::strcmp(argv[1], "info")) return info(argv[2]);
    if (argc >= 5 && !std::strcmp(argv[1], "avatar")) {
        int tex = 1024;
        float lod1 = 0.35f;
        for (int k = 5; k < argc; ++k) {
            if (!std::strcmp(argv[k], "--tex") && k + 1 < argc) tex = std::atoi(argv[++k]);
            else if (!std::strcmp(argv[k], "--lod1") && k + 1 < argc) lod1 = (float)std::atof(argv[++k]);
        }
        return bakeAvatar(argv[2], argv[3], argv[4], tex, lod1);
    }
    if (argc >= 4 && !std::strcmp(argv[1], "anim")) {
        float fps = 30.f;
        int stack = 0;
        for (int k = 4; k < argc; ++k) {
            if (!std::strcmp(argv[k], "--fps") && k + 1 < argc) fps = (float)std::atof(argv[++k]);
            else if (!std::strcmp(argv[k], "--stack") && k + 1 < argc) stack = std::atoi(argv[++k]);
        }
        return bakeAnim(argv[2], argv[3], fps, stack);
    }
    std::printf("usage: CharBaker info <fbx> | avatar <fbx> <outDir> <name> [--tex N] [--lod1 F] | anim <fbx> <out.dca> [--fps N]\n");
    return 1;
}
