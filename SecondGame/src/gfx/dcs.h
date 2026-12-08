#pragma once
// Baked skinned characters (tools/charbaker.cpp -> gfx/skinned.cpp, actors/anim.cpp).
//
// ".dcs" skinned model:
//   "DCS1" u32 version
//   u32 jointCount, DcsJoint[jointCount]          (parents before children)
//   u32 paletteCount, u16 palette[paletteCount]    (skinning slot -> joint; vertices index slots)
//   u32 materialCount, DcmMaterial[materialCount]
//   u32 lodCount, per LOD: u32 partCount, per part: u32 material, u32 vertexCount, u32 indexCount,
//                                         DcsVertex[vertexCount], u32[indexCount]
//   float bmin[3], bmax[3]                         (bind pose, model space: metres, +Y up, faces -Z;
//                                                   the baker turns Rocketbox rigs 180 degrees)
//
// ".dca" animation clip (resampled, retargeted by joint name at runtime):
//   "DCA1" u32 version
//   u32 jointCount, u32 frameCount, float fps, float duration
//   float rootSpeed[3]          average root velocity (m/s, model space) removed from the clip ("in place")
//   float refHipHeight          rest height of the root joint in the source rig (retarget scale)
//   char names[jointCount][48]
//   u8 hasTranslation[jointCount]
//   per frame: per joint: i16 rot[4] (quaternion * 32767)
//              per joint with translation: float t[3]
#include <cstdint>

#include "gfx/dcm.h"

struct DcsJoint {
    char name[48];
    int32_t parent;   // -1 for the root
    float t[3];       // rest local translation
    float r[4];       // rest local rotation (x, y, z, w)
    float s[3];       // rest local scale
    float invBind[16];  // column-major inverse bind matrix (model space -> joint space)
};

struct DcsVertex {  // = gfx SkinVertex (68 bytes)
    float pos[3];
    float nrm[3];
    float uv[2];
    float tan[4];
    uint8_t joints[4];  // palette slots
    float weights[4];
};

static constexpr uint32_t kDcsVersion = 1;
static constexpr uint32_t kDcaVersion = 1;
static constexpr int kDcsMaxPalette = 96;  // = uBones[] in shaders/mesh.glsl
