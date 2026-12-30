#include "ModelFile.h"

#include "VrMath.h"

#include <nlohmann/json.hpp>
#include <wincodec.h>
#include <winrt/base.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>

using nlohmann::json;

namespace {

using Mat = std::array<double, 16>;  // column-major, as in glTF

Mat Multiply(const Mat& a, const Mat& b) {
  Mat m{};
  for (int c = 0; c < 4; ++c)
    for (int r = 0; r < 4; ++r)
      for (int k = 0; k < 4; ++k) m[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
  return m;
}

Mat LocalMatrix(const json& node) {
  Mat m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  if (node.contains("matrix")) {
    for (size_t i = 0; i < 16; ++i) m[i] = node["matrix"].at(i).get<double>();
    return m;
  }
  Quat q;
  if (node.contains("rotation")) {
    const auto& r = node["rotation"];
    q = {r.at(0).get<float>(), r.at(1).get<float>(), r.at(2).get<float>(), r.at(3).get<float>()};
  }
  const Pose p = Pose::FromQuat(q, {});
  double s[3]{1, 1, 1}, t[3]{};
  for (size_t i = 0; i < 3; ++i) {
    if (node.contains("scale")) s[i] = node["scale"].at(i).get<double>();
    if (node.contains("translation")) t[i] = node["translation"].at(i).get<double>();
  }
  for (int c = 0; c < 3; ++c)
    for (int r = 0; r < 3; ++r) m[c * 4 + r] = p.r[r][c] * s[c];
  for (int r = 0; r < 3; ++r) m[12 + r] = t[r];
  return m;
}

uint8_t Unorm(double v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.0, 1.0) * 255.0)); }
uint8_t Srgb(double v) {
  v = std::clamp(v, 0.0, 1.0);
  return Unorm(v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1.0 / 2.4) - 0.055);
}

class Reader {
 public:
  Reader(ModelFile& out, json doc, std::vector<uint8_t> bin) : out_(out), doc_(std::move(doc)), bin_(std::move(bin)) {}

  void Run() {
    const Mat identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const auto& scene = doc_.at("scenes").at(doc_.value("scene", size_t{0}));
    for (const auto& n : scene.at("nodes")) Node(n.get<size_t>(), identity, 0);
    if (out_.indices.empty()) throw std::runtime_error("no triangles");
    Center();
  }

 private:
  struct Accessor {
    const uint8_t* data = nullptr;
    size_t count = 0, stride = 0;
    int type = 0, components = 0;
    bool normalized = false;

    double Get(size_t i, int c) const {
      const uint8_t* p = data + i * stride;
      switch (type) {
        case 5126: { float v; std::memcpy(&v, p + c * 4, 4); return std::isfinite(v) ? v : 0.0f; }
        case 5125: { uint32_t v; std::memcpy(&v, p + c * 4, 4); return v; }
        case 5123: { uint16_t v; std::memcpy(&v, p + c * 2, 2); return normalized ? v / 65535.0 : v; }
        default: { const uint8_t v = p[c]; return normalized ? v / 255.0 : v; }
      }
    }
  };

  // Bytes of a buffer view from `offset` on; throws when `size` bytes are not there
  const uint8_t* View(size_t view, size_t offset, size_t size, size_t* stride = nullptr) const {
    const auto& v = doc_.at("bufferViews").at(view);
    if (v.value("buffer", size_t{0}) != 0) throw std::runtime_error("external buffers are not supported");
    const size_t start = v.value("byteOffset", size_t{0}), length = v.at("byteLength").get<size_t>();
    if (start > bin_.size() || length > bin_.size() - start || offset > length || size > length - offset)
      throw std::runtime_error("data outside of the file");
    if (stride) *stride = v.value("byteStride", size_t{0});
    return bin_.data() + start + offset;
  }

  Accessor Access(size_t index, int components) const {
    const auto& a = doc_.at("accessors").at(index);
    if (a.contains("sparse") || !a.contains("bufferView")) throw std::runtime_error("sparse data is not supported");
    Accessor r;
    r.type = a.at("componentType").get<int>();
    r.count = a.at("count").get<size_t>();
    r.normalized = a.value("normalized", false);
    const std::string type = a.at("type").get<std::string>();
    r.components = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : 0;
    const size_t bytes = r.type == 5126 || r.type == 5125 ? 4 : r.type == 5123 ? 2 : r.type == 5121 ? 1 : 0;
    if (!bytes || r.components < components || r.count == 0 || r.count > model::kMaxIndices)
      throw std::runtime_error("unsupported data type");
    const size_t element = bytes * static_cast<size_t>(r.components);
    const size_t view = a.at("bufferView").get<size_t>(), offset = a.value("byteOffset", size_t{0});
    View(view, offset, element, &r.stride);
    if (!r.stride) r.stride = element;
    if (r.stride < element || r.stride > 255) throw std::runtime_error("bad stride");
    r.data = View(view, offset, r.stride * (r.count - 1) + element);
    return r;
  }

  void Node(size_t index, const Mat& parent, int depth) {
    if (depth > 32) throw std::runtime_error("nodes nested too deeply");
    const auto& node = doc_.at("nodes").at(index);
    const Mat world = Multiply(parent, LocalMatrix(node));
    if (node.contains("mesh"))
      for (const auto& p : doc_.at("meshes").at(node["mesh"].get<size_t>()).at("primitives")) Primitive(p, world);
    if (node.contains("children"))
      for (const auto& c : node["children"]) Node(c.get<size_t>(), world, depth + 1);
  }

  void Primitive(const json& p, const Mat& m) {
    if (p.value("mode", 4) != 4) return;  // triangles only
    const auto& attributes = p.at("attributes");
    const Accessor pos = Access(attributes.at("POSITION").get<size_t>(), 3);
    Accessor nrm, uv, col;
    if (attributes.contains("NORMAL")) nrm = Access(attributes["NORMAL"].get<size_t>(), 3);
    if (attributes.contains("TEXCOORD_0")) uv = Access(attributes["TEXCOORD_0"].get<size_t>(), 2);
    if (attributes.contains("COLOR_0")) col = Access(attributes["COLOR_0"].get<size_t>(), 3);

    double base[3]{1, 1, 1}, rough = 1, metal = 1, emission = 0;
    int32_t texture = -1;
    if (p.contains("material")) {
      const auto& mat = doc_.at("materials").at(p["material"].get<size_t>());
      const json pbr = mat.value("pbrMetallicRoughness", json::object());
      if (pbr.contains("baseColorFactor"))
        for (size_t i = 0; i < 3; ++i) base[i] = pbr["baseColorFactor"].at(i).get<double>();
      rough = pbr.value("roughnessFactor", 1.0);
      metal = pbr.value("metallicFactor", 1.0);
      if (pbr.contains("baseColorTexture") && uv.data) texture = Image(pbr["baseColorTexture"].at("index").get<size_t>());
      if (mat.contains("emissiveFactor"))
        for (size_t i = 0; i < 3; ++i) emission = std::max(emission, mat["emissiveFactor"].at(i).get<double>());
    } else {
      metal = 0;
    }

    const size_t first = out_.vertices.size();
    if (first + pos.count > model::kMaxVertices) throw std::runtime_error("too many vertices");
    for (size_t i = 0; i < pos.count; ++i) {
      model::Vertex v{};
      const double x = pos.Get(i, 0), y = pos.Get(i, 1), z = pos.Get(i, 2);
      for (int r = 0; r < 3; ++r) v.position[r] = static_cast<float>(m[r] * x + m[4 + r] * y + m[8 + r] * z + m[12 + r]);
      if (i < nrm.count) {
        const double a = nrm.Get(i, 0), b = nrm.Get(i, 1), c = nrm.Get(i, 2);
        double n[3], l = 0;
        for (int r = 0; r < 3; ++r) {
          // divided by the squared scale of each axis = inverse transpose (rotation + scale)
          const auto sq = [&](int k) { return std::max(1e-12, m[k] * m[k] + m[k + 1] * m[k + 1] + m[k + 2] * m[k + 2]); };
          n[r] = m[r] * a / sq(0) + m[4 + r] * b / sq(4) + m[8 + r] * c / sq(8);
          l += n[r] * n[r];
        }
        l = std::sqrt(std::max(l, 1e-20));
        for (int r = 0; r < 3; ++r) v.normal[r] = static_cast<float>(n[r] / l);
      }
      if (i < uv.count) v.uv[0] = static_cast<float>(uv.Get(i, 0)), v.uv[1] = static_cast<float>(uv.Get(i, 1));
      for (int c = 0; c < 3; ++c) v.color[c] = Srgb(base[c] * (i < col.count ? col.Get(i, c) : 1.0));
      v.color[3] = 255;
      v.material[0] = Unorm(rough);
      v.material[1] = Unorm(metal);
      v.material[2] = Unorm(emission);
      out_.vertices.push_back(v);
    }

    model::Part part{static_cast<uint32_t>(out_.indices.size()), 0, texture};
    Accessor idx;
    if (p.contains("indices")) idx = Access(p["indices"].get<size_t>(), 1);
    const size_t n = (idx.data ? idx.count : pos.count) / 3 * 3;
    if (out_.indices.size() + n > model::kMaxIndices) throw std::runtime_error("too many triangles");
    for (size_t i = 0; i < n; ++i) {
      const size_t k = idx.data ? static_cast<size_t>(idx.Get(i, 0)) : i;
      if (k >= pos.count) throw std::runtime_error("bad vertex index");
      out_.indices.push_back(static_cast<uint32_t>(first + k));
    }
    part.indexCount = static_cast<uint32_t>(n);
    if (!nrm.data) FlatNormals(part);
    if (!out_.parts.empty() && out_.parts.back().texture == texture)
      out_.parts.back().indexCount += part.indexCount;
    else if (n)
      out_.parts.push_back(part);
    if (out_.parts.size() > model::kMaxParts) throw std::runtime_error("too many parts");
  }

  void FlatNormals(const model::Part& part) {
    for (uint32_t i = part.firstIndex; i + 2 < part.firstIndex + part.indexCount; i += 3) {
      Vec3 p[3];
      for (uint32_t k = 0; k < 3; ++k) {
        const float* v = out_.vertices[out_.indices[i + k]].position;
        p[k] = {v[0], v[1], v[2]};
      }
      const Vec3 n = (p[1] - p[0]).Cross(p[2] - p[0]).Normalized();
      for (uint32_t k = 0; k < 3; ++k) {
        float* v = out_.vertices[out_.indices[i + k]].normal;
        v[0] = n.x, v[1] = n.y, v[2] = n.z;
      }
    }
  }

  int32_t Image(size_t texture) {
    const size_t source = doc_.at("textures").at(texture).at("source").get<size_t>();
    for (size_t i = 0; i < sources_.size(); ++i)
      if (sources_[i] == source) return static_cast<int32_t>(i);
    if (sources_.size() >= model::kMaxTextures) throw std::runtime_error("too many textures");
    const auto& image = doc_.at("images").at(source);
    if (!image.contains("bufferView")) throw std::runtime_error("textures must be inside of the .glb file");
    const size_t view = image["bufferView"].get<size_t>();
    const size_t bytes = doc_.at("bufferViews").at(view).at("byteLength").get<size_t>();
    out_.images.push_back(Decode(View(view, 0, bytes), bytes));
    sources_.push_back(source);
    return static_cast<int32_t>(sources_.size() - 1);
  }

  static ModelFile::Image Decode(const uint8_t* data, size_t bytes) {
    ModelFile::Image out;
    const auto wic = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
    winrt::com_ptr<IWICStream> stream;
    winrt::com_ptr<IWICBitmapDecoder> decoder;
    winrt::com_ptr<IWICBitmapFrameDecode> frame;
    winrt::check_hresult(wic->CreateStream(stream.put()));
    winrt::check_hresult(stream->InitializeFromMemory(const_cast<BYTE*>(data), static_cast<DWORD>(bytes)));
    winrt::check_hresult(wic->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.put()));
    winrt::check_hresult(decoder->GetFrame(0, frame.put()));
    UINT w = 0, h = 0;
    winrt::check_hresult(frame->GetSize(&w, &h));
    if (!w || !h) throw std::runtime_error("empty texture");
    winrt::com_ptr<IWICBitmapSource> src = frame.as<IWICBitmapSource>();
    if (std::max(w, h) > model::kMaxTextureSize) {
      const double s = static_cast<double>(model::kMaxTextureSize) / std::max(w, h);
      w = std::max(1u, static_cast<UINT>(w * s));
      h = std::max(1u, static_cast<UINT>(h * s));
      winrt::com_ptr<IWICBitmapScaler> scaler;
      winrt::check_hresult(wic->CreateBitmapScaler(scaler.put()));
      winrt::check_hresult(scaler->Initialize(src.get(), w, h, WICBitmapInterpolationModeFant));
      src = scaler.as<IWICBitmapSource>();
    }
    winrt::com_ptr<IWICFormatConverter> converter;
    winrt::check_hresult(wic->CreateFormatConverter(converter.put()));
    winrt::check_hresult(converter->Initialize(src.get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr,
                                               0.0, WICBitmapPaletteTypeCustom));
    out.width = w;
    out.height = h;
    out.rgba.resize(static_cast<size_t>(w) * h * 4);
    winrt::check_hresult(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(out.rgba.size()), out.rgba.data()));
    return out;
  }

  void Center() {
    float lo[3]{1e9f, 1e9f, 1e9f}, hi[3]{-1e9f, -1e9f, -1e9f};
    for (const auto& v : out_.vertices)
      for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v.position[k]), hi[k] = std::max(hi[k], v.position[k]);
    for (int k = 0; k < 3; ++k) out_.size[k] = hi[k] - lo[k];
    if (!(out_.size[0] > 1e-6f) || !(out_.size[0] < 1e6f)) throw std::runtime_error("the model has no width");
    for (auto& v : out_.vertices)
      for (int k = 0; k < 3; ++k) v.position[k] -= 0.5f * (lo[k] + hi[k]);
  }

  ModelFile& out_;
  json doc_;
  std::vector<uint8_t> bin_;
  std::vector<size_t> sources_;  // glTF image index of each entry in out_.images
};

}  // namespace

bool ModelFile::Load(const std::filesystem::path& file, std::string& error) {
  *this = {};
  try {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("cannot open the file");
    const auto length = static_cast<uint64_t>(in.tellg());
    if (length < 20 || length > 256u * 1024 * 1024) throw std::runtime_error("not a .glb file, or larger than 256 MB");
    std::vector<uint8_t> data(static_cast<size_t>(length));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(length)))
      throw std::runtime_error("cannot read the file");
    const auto u32 = [&](size_t at) { uint32_t v; std::memcpy(&v, data.data() + at, 4); return v; };
    if (u32(0) != 0x46546C67 || u32(4) != 2) throw std::runtime_error("not a binary glTF 2.0 file (.glb)");
    json doc;
    std::vector<uint8_t> bin;
    for (size_t at = 12; at + 8 <= data.size();) {
      const size_t chunk = u32(at), type = u32(at + 4);
      at += 8;
      if (chunk > data.size() - at) throw std::runtime_error("the file is cut off");
      if (type == 0x4E4F534A) doc = json::parse(data.begin() + at, data.begin() + at + chunk);
      if (type == 0x004E4942 && bin.empty()) bin.assign(data.begin() + at, data.begin() + at + chunk);
      at += chunk;
    }
    Reader(*this, std::move(doc), std::move(bin)).Run();
    return true;
  } catch (const winrt::hresult_error&) {
    error = "a texture cannot be read";
  } catch (const std::exception& e) {
    error = e.what();
  }
  *this = {};
  return false;
}
