#pragma once

#include "ModelIpc.h"

#include <filesystem>
#include <string>
#include <vector>

// A 3D model read from a binary glTF file (.glb): triangles with base color (factor, vertex color,
// embedded PNG/JPG texture), roughness, metallic and emission. No animation, no transparency.
struct ModelFile {
  struct Image {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba;
  };
  std::vector<model::Vertex> vertices;  // centered on the origin
  std::vector<uint32_t> indices;
  std::vector<model::Part> parts;
  std::vector<Image> images;
  float size[3]{};

  bool Load(const std::filesystem::path& file, std::string& error);
};
