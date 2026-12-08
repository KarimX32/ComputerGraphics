#pragma once
// ".dcm" baked model format, written by tools/baker and read by gfx/model.cpp.
//   "DCM1" u32 version
//   u32 materialCount, DcmMaterial[materialCount]
//   u32 lodCount, per LOD: u32 partCount, per part: u32 material, u32 vertexCount, u32 indexCount,
//                                         DcmVertex[vertexCount], u32[indexCount]
//   float bmin[3], bmax[3]
#include <cstdint>

struct DcmVertex {  // identical layout to gfx Vertex (48 bytes)
    float pos[3];
    float nrm[3];
    float uv[2];
    float tan[4];
};

enum DcmFlags : uint32_t { DCM_ALPHA = 1, DCM_TWOSIDED = 2, DCM_FOLIAGE = 4, DCM_EMISSIVE = 8 };

struct DcmMaterial {
    char albedo[96];  // file names relative to the .dcm, "" = none
    char normal[96];
    char orm[96];     // ao r, roughness g, metal b
    float color[4];   // base colour factor
    float rough, metal;
    uint32_t flags;
    float emissive[3];
};

static constexpr uint32_t kDcmVersion = 1;
