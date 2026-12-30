#include "ModelSource.h"

#include "Ipc.h"
#include "Lang.h"
#include "Log.h"
#include "ModelFile.h"
#include "Util.h"

#include <algorithm>
#include <cstring>
#include <format>

ModelSource::ModelSource(const WindowConfig& cfg, const std::filesystem::path& baseDir, uint32_t appInstance,
                         uint32_t generation)
    : generation_(generation), file_(cfg.model) {
  if (cfg.model.empty()) {
    error_ = T("kein Modell ausgewählt", "no model selected");
    return;
  }
  Load(Find(cfg.model, baseDir), appInstance);
  if (error_.empty())
    Log("Model '{}': {} loaded, {} triangles", cfg.name, file_, triangles_);
  else
    Log("Model '{}': cannot load {}: {}", cfg.name, file_, error_);
}

ModelSource::~ModelSource() {
  if (mapping_) CloseHandle(mapping_);
}

void ModelSource::Load(const std::filesystem::path& file, uint32_t appInstance) {
  ModelFile m;
  if (!m.Load(file, error_)) return;
  triangles_ = m.indices.size() / 3;

  model::Header h{};
  h.magic = model::kMagic;
  h.vertexCount = static_cast<uint32_t>(m.vertices.size());
  h.indexCount = static_cast<uint32_t>(m.indices.size());
  h.partCount = static_cast<uint32_t>(m.parts.size());
  h.textureCount = static_cast<uint32_t>(m.images.size());
  std::copy(std::begin(m.size), std::end(m.size), h.size);
  std::copy(m.parts.begin(), m.parts.end(), h.parts);
  uint64_t at = (sizeof(h) + 15) & ~15ull;
  const auto place = [&](uint64_t bytes) {
    const uint64_t offset = at;
    at = (at + bytes + 15) & ~15ull;
    return offset;
  };
  h.vertexOffset = place(m.vertices.size() * sizeof(model::Vertex));
  h.indexOffset = place(m.indices.size() * sizeof(uint32_t));
  for (size_t i = 0; i < m.images.size(); ++i)
    h.textures[i] = {m.images[i].width, m.images[i].height, place(m.images[i].rgba.size())};
  h.totalSize = at;

  mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, static_cast<DWORD>(at >> 32),
                                static_cast<DWORD>(at), ipc::ModelName(appInstance, generation_).c_str());
  auto* p = mapping_ ? static_cast<uint8_t*>(MapViewOfFile(mapping_, FILE_MAP_WRITE, 0, 0, 0)) : nullptr;
  if (!p) {
    if (mapping_) CloseHandle(mapping_);
    mapping_ = nullptr;
    error_ = "not enough memory";
    return;
  }
  std::memcpy(p + h.vertexOffset, m.vertices.data(), m.vertices.size() * sizeof(model::Vertex));
  std::memcpy(p + h.indexOffset, m.indices.data(), m.indices.size() * sizeof(uint32_t));
  for (size_t i = 0; i < m.images.size(); ++i)
    std::memcpy(p + h.textures[i].offset, m.images[i].rgba.data(), m.images[i].rgba.size());
  std::memcpy(p, &h, sizeof(h));
  UnmapViewOfFile(p);
}

std::string ModelSource::Status() const {
  if (!error_.empty()) return file_.empty() ? error_ : file_ + ": " + error_;
  return i18n::English() ? std::format("3D model {} ({} triangles)", file_, triangles_)
                         : std::format("3D-Modell {} ({} Dreiecke)", file_, triangles_);
}

std::vector<std::string> ModelSource::List(const std::filesystem::path& baseDir) {
  std::vector<std::string> names;
  for (const auto& dir : {ExeDir() / "resources" / "models", UserFolder(baseDir)}) {
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
      if (ToLower(it->path().extension().wstring()) == L".glb")
        names.push_back(WideToUtf8(it->path().filename().wstring()));
  }
  std::sort(names.begin(), names.end());
  names.erase(std::unique(names.begin(), names.end()), names.end());
  return names;
}

std::filesystem::path ModelSource::Find(const std::string& name, const std::filesystem::path& baseDir) {
  const std::filesystem::path file(Utf8ToWide(name));
  std::error_code ec;
  if (const auto own = UserFolder(baseDir) / file; std::filesystem::exists(own, ec)) return own;  // also absolute paths
  return ExeDir() / "resources" / "models" / file;
}

float ModelSource::NaturalWidth(const std::string& name, const std::filesystem::path& baseDir) {
  ModelFile m;
  std::string error;
  return m.Load(Find(name, baseDir), error) ? m.size[0] : 0.0f;
}
