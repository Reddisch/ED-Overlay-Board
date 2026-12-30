#pragma once
// A 3D model on its way from the companion app (reads the .glb file) to the layer (draws it in the
// game process): one read-only mapping per loaded model, named by ipc::ModelName. The layer copies
// it to the GPU once and checks everything it reads, a broken file must never hurt the game.

#include <cstdint>

namespace model {

constexpr uint32_t kMagic = 0x444D4445;  // "EDMD"
constexpr uint32_t kMaxVertices = 1'000'000, kMaxIndices = 3'000'000, kMaxParts = 64, kMaxTextures = 32;
constexpr uint32_t kMaxTextureSize = 2048;

struct Vertex {
  float position[3];  // meters, the middle of the model is the origin; +X right, +Y up, the front faces +Z
  float normal[3];
  float uv[2];
  uint8_t color[4];     // base color, sRGB
  uint8_t material[4];  // roughness, metallic, emission, unused
};
static_assert(sizeof(Vertex) == 40);

struct Part {
  uint32_t firstIndex, indexCount;
  int32_t texture;  // -1 = plain color
};

struct Texture {
  uint32_t width, height;
  uint64_t offset;  // RGBA8 (sRGB) pixels, from the start of the mapping
};

struct Header {
  uint32_t magic;
  uint32_t vertexCount, indexCount, partCount, textureCount;
  float size[3];  // extent of the model
  uint64_t vertexOffset, indexOffset;
  uint64_t totalSize;
  Part parts[kMaxParts];
  Texture textures[kMaxTextures];
};

}  // namespace model
