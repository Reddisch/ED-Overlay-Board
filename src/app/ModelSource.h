#pragma once

#include "Config.h"
#include "ContentSource.h"

#include <filesystem>
#include <string>
#include <vector>

// A 3D model (.glb). The app only loads it and hands it to the layer (ModelIpc.h), which draws it
// for each eye.
class ModelSource : public ContentSource {
 public:
  // generation: unique number for ipc::ModelName
  ModelSource(const WindowConfig& cfg, const std::filesystem::path& baseDir, uint32_t appInstance, uint32_t generation);
  ~ModelSource() override;
  ModelSource(const ModelSource&) = delete;
  ModelSource& operator=(const ModelSource&) = delete;

  ID3D11Texture2D* Update(bool&) override { return nullptr; }  // no flat picture
  uint32_t ModelGeneration() const override { return mapping_ ? generation_ : 0; }
  std::string Status() const override;

  // The supplied models (resources\models next to the exe) and the user's own (models in the config folder)
  static std::filesystem::path UserFolder(const std::filesystem::path& baseDir) { return baseDir / "models"; }
  static std::vector<std::string> List(const std::filesystem::path& baseDir);
  static std::filesystem::path Find(const std::string& name, const std::filesystem::path& baseDir);
  static float NaturalWidth(const std::string& name, const std::filesystem::path& baseDir);  // meters, 0 = cannot be read

 private:
  void Load(const std::filesystem::path& file, uint32_t appInstance);

  uint32_t generation_;
  HANDLE mapping_ = nullptr;
  std::string file_, error_;
  size_t triangles_ = 0;
};
