#include "ModelRenderer.h"

#include "Log.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <format>

namespace {

constexpr float kNear = 0.03f;  // meters: closer than this the model is not drawn

constexpr char kHlsl[] = R"(
cbuffer Params : register(b0) {
  row_major float4x4 clip;   // cockpit -> picture of this eye
  row_major float4x4 world;  // model -> cockpit
  float4 eye;                // w: highlight
  float4 tint;               // w: opacity
};
SamplerState smp : register(s0);
Texture2D tex : register(t0);

struct VsIn {
  float3 pos : POSITION; float3 nrm : NORMAL; float2 uv : TEXCOORD0; float4 col : COLOR0; float4 mat : COLOR1;
};
struct VsOut {
  float4 pos : SV_Position; float3 wpos : TEXCOORD0; float3 nrm : TEXCOORD1; float2 uv : TEXCOORD2;
  float3 col : COLOR0; nointerpolation float3 mat : COLOR1;
};

VsOut vsMain(VsIn i) {
  VsOut o;
  float4 p = mul(world, float4(i.pos, 1));
  o.wpos = p.xyz;
  o.pos = mul(clip, float4(p.xyz, 1));
  o.nrm = mul((float3x3)world, i.nrm);
  o.uv = i.uv;
  o.col = pow(abs(i.col.rgb), 2.2);
  o.mat = i.mat.xyz;
  return o;
}

static const float3 kKey = normalize(float3(-0.35, 0.75, 0.60));   // light above and behind the pilot
static const float3 kFill = normalize(float3(0.80, 0.10, 0.45));

// What a surface reflects: a dark cockpit, a bright canopy above, and the key light as a soft panel
float3 Surroundings(float3 d, float rough) {
  float3 c = lerp(float3(0.045, 0.036, 0.030), float3(0.34, 0.37, 0.41), smoothstep(-0.15 - rough, 0.55 + rough, d.y));
  c += float3(0.10, 0.06, 0.03) * exp(-12 * d.y * d.y) * (1 - rough);          // instruments at the horizon
  c += float3(0.46, 0.46, 0.45) * smoothstep(-0.2, 1.0, d.z) * (0.75 + 0.25 * d.y);  // light behind the pilot
  float s = saturate(dot(d, kKey));
  return c + float3(2.6, 2.4, 2.1) * pow(s, lerp(90, 3, sqrt(rough))) * lerp(1, 0.12, rough);
}

float4 psMain(VsOut i, bool front : SV_IsFrontFace) : SV_Target {
  float3 v = normalize(eye.xyz - i.wpos);
  float3 n = normalize(i.nrm);
  if (dot(n, v) < 0 && !front) n = -n;
  float rough = clamp(i.mat.x, 0.05, 1), metal = i.mat.y;
  float3 base = i.col * tex.Sample(smp, i.uv).rgb;

  float nv = saturate(dot(n, v)) + 1e-4;
  float3 f0 = lerp(0.04, base, metal);
  float3 f = f0 + (max(1 - rough, f0) - f0) * pow(1 - nv, 5);
  float key = saturate(dot(n, kKey)), fill = saturate(dot(n, kFill));
  float3 ambient = lerp(float3(0.10, 0.085, 0.075), float3(0.30, 0.31, 0.34), n.y * 0.5 + 0.5);
  float3 c = base * (1 - metal) * (ambient + key * float3(0.95, 0.90, 0.82) + fill * float3(0.16, 0.18, 0.22));
  c += f * Surroundings(reflect(-v, n), rough);
  c = lerp(c, base, i.mat.z);

  float rim = pow(1 - nv, 2);
  c += eye.w * float3(1.0, 0.27, 0.01) * (0.06 + 1.2 * rim);
  c = c / (1 + max(0, c - 0.75) * 0.8);  // bright spots fade out softly
  return float4(saturate(c) * tint.rgb * tint.w, tint.w);
}
)";

struct Params {
  float clip[4][4];
  float world[4][4];
  float eye[4];
  float tint[4];
};

ComPtr<ID3DBlob> Compile(const char* entry, const char* target) {
  ComPtr<ID3DBlob> code, errors;
  const HRESULT hr = D3DCompile(kHlsl, sizeof(kHlsl) - 1, "model", nullptr, nullptr, entry, target,
                                D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, code.GetAddressOf(), errors.GetAddressOf());
  if (FAILED(hr)) {
    Log("Model shader {}: compile failed 0x{:08X} {}", entry, static_cast<uint32_t>(hr),
        errors ? static_cast<const char*>(errors->GetBufferPointer()) : "");
    return nullptr;
  }
  return code;
}

Vec3 Axis(const Pose& p, int c) { return {p.r[0][c], p.r[1][c], p.r[2][c]}; }

}  // namespace

ModelRenderer::ModelRenderer(ID3D11Device* device, ID3D11DeviceContext* context) : device_(device), context_(context) {
  device_.As(&device1_);
  context_.As(&context1_);
}

bool ModelRenderer::InitPipeline() {
  if (tried_) return ok_;
  tried_ = true;
  error_ = "cannot create the render pipeline";
  if (!device1_ || !context1_) return false;
  const D3D_FEATURE_LEVEL level = device_->GetFeatureLevel();
  const UINT flags = (device_->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED)
                         ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED
                         : 0;
  if (FAILED(device1_->CreateDeviceContextState(flags, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr,
                                                state_.GetAddressOf())))
    return false;
  const auto vs = Compile("vsMain", "vs_5_0"), ps = Compile("psMain", "ps_5_0");
  if (!vs || !ps) return false;
  device_->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, vs_.GetAddressOf());
  device_->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, ps_.GetAddressOf());
  const D3D11_INPUT_ELEMENT_DESC el[] = {
      {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(model::Vertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
      {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(model::Vertex, normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
      {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(model::Vertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
      {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(model::Vertex, color), D3D11_INPUT_PER_VERTEX_DATA, 0},
      {"COLOR", 1, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(model::Vertex, material), D3D11_INPUT_PER_VERTEX_DATA, 0}};
  device_->CreateInputLayout(el, static_cast<UINT>(std::size(el)), vs->GetBufferPointer(), vs->GetBufferSize(),
                             layout_.GetAddressOf());

  D3D11_BUFFER_DESC bd{};
  bd.ByteWidth = sizeof(Params);
  bd.Usage = D3D11_USAGE_DYNAMIC;
  bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
  device_->CreateBuffer(&bd, nullptr, cb_.GetAddressOf());

  D3D11_SAMPLER_DESC sd{};
  sd.Filter = D3D11_FILTER_ANISOTROPIC;
  sd.MaxAnisotropy = 8;
  sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
  sd.MaxLOD = D3D11_FLOAT32_MAX;
  device_->CreateSamplerState(&sd, sampler_.GetAddressOf());

  D3D11_RASTERIZER_DESC rd{};
  rd.FillMode = D3D11_FILL_SOLID;
  rd.CullMode = D3D11_CULL_NONE;  // model files are not always clean
  rd.FrontCounterClockwise = TRUE;
  rd.DepthClipEnable = TRUE;
  rd.MultisampleEnable = TRUE;
  device_->CreateRasterizerState(&rd, raster_.GetAddressOf());

  D3D11_DEPTH_STENCIL_DESC dd{};
  dd.DepthEnable = TRUE;
  dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
  dd.DepthFunc = D3D11_COMPARISON_LESS;
  device_->CreateDepthStencilState(&dd, depthState_.GetAddressOf());

  const uint32_t white = 0xFFFFFFFF;
  D3D11_TEXTURE2D_DESC td{};
  td.Width = td.Height = td.MipLevels = td.ArraySize = 1;
  td.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
  td.SampleDesc.Count = 1;
  td.Usage = D3D11_USAGE_IMMUTABLE;
  td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  const D3D11_SUBRESOURCE_DATA init{&white, 4, 0};
  ComPtr<ID3D11Texture2D> tex;
  if (SUCCEEDED(device_->CreateTexture2D(&td, &init, tex.GetAddressOf())))
    device_->CreateShaderResourceView(tex.Get(), nullptr, white_.GetAddressOf());

  UINT quality = 0;
  if (SUCCEEDED(device_->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 4, &quality)) && quality > 0)
    samples_ = 4;
  ok_ = vs_ && ps_ && layout_ && cb_ && sampler_ && raster_ && depthState_ && white_;
  if (ok_) error_.clear();
  return ok_;
}

std::unique_ptr<ModelRenderer::Model> ModelRenderer::Open(const std::wstring& mapping, std::string& error) {
  struct Mapped {
    HANDLE handle = nullptr;
    const uint8_t* data = nullptr;
    ~Mapped() {
      if (data) UnmapViewOfFile(data);
      if (handle) CloseHandle(handle);
    }
  } map;
  map.handle = OpenFileMappingW(FILE_MAP_READ, FALSE, mapping.c_str());
  if (map.handle) map.data = static_cast<const uint8_t*>(MapViewOfFile(map.handle, FILE_MAP_READ, 0, 0, 0));
  MEMORY_BASIC_INFORMATION info{};
  if (!map.data || !VirtualQuery(map.data, &info, sizeof(info)) || info.RegionSize < sizeof(model::Header)) {
    error = "the app does not provide it";
    return nullptr;
  }
  model::Header h;
  std::memcpy(&h, map.data, sizeof(h));
  const uint64_t size = info.RegionSize;
  const auto inside = [&](uint64_t offset, uint64_t bytes) { return offset <= size && bytes <= size - offset; };
  bool good = h.magic == model::kMagic && h.vertexCount > 0 && h.vertexCount <= model::kMaxVertices &&
              h.indexCount > 0 && h.indexCount <= model::kMaxIndices && h.partCount <= model::kMaxParts &&
              h.textureCount <= model::kMaxTextures && inside(h.vertexOffset, uint64_t{h.vertexCount} * sizeof(model::Vertex)) &&
              inside(h.indexOffset, uint64_t{h.indexCount} * 4) && h.size[0] > 1e-6f && h.size[1] >= 0 && h.size[2] >= 0;
  for (uint32_t i = 0; good && i < h.partCount; ++i)
    good = h.parts[i].firstIndex <= h.indexCount && h.parts[i].indexCount <= h.indexCount - h.parts[i].firstIndex &&
           h.parts[i].texture < static_cast<int32_t>(h.textureCount);
  for (uint32_t i = 0; good && i < h.textureCount; ++i) {
    const auto& t = h.textures[i];
    good = t.width > 0 && t.height > 0 && t.width <= model::kMaxTextureSize && t.height <= model::kMaxTextureSize &&
           inside(t.offset, uint64_t{t.width} * t.height * 4);
  }
  if (!good) {
    error = "invalid model data";
    return nullptr;
  }

  auto m = std::make_unique<Model>();
  std::copy(std::begin(h.size), std::end(h.size), m->size);
  m->parts.assign(h.parts, h.parts + h.partCount);
  const auto buffer = [&](uint64_t offset, uint32_t bytes, UINT bind, ComPtr<ID3D11Buffer>& out) {
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = bytes;
    bd.Usage = D3D11_USAGE_IMMUTABLE;
    bd.BindFlags = bind;
    const D3D11_SUBRESOURCE_DATA init{map.data + offset, 0, 0};
    return SUCCEEDED(device_->CreateBuffer(&bd, &init, out.GetAddressOf()));
  };
  bool ok = buffer(h.vertexOffset, h.vertexCount * static_cast<uint32_t>(sizeof(model::Vertex)), D3D11_BIND_VERTEX_BUFFER,
                   m->vertices) &&
            buffer(h.indexOffset, h.indexCount * 4, D3D11_BIND_INDEX_BUFFER, m->indices);
  for (uint32_t i = 0; ok && i < h.textureCount; ++i) {
    const auto& t = h.textures[i];
    D3D11_TEXTURE2D_DESC td{};
    td.Width = t.width;
    td.Height = t.height;
    td.MipLevels = 0;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11ShaderResourceView> srv;
    ok = SUCCEEDED(device_->CreateTexture2D(&td, nullptr, tex.GetAddressOf())) &&
         SUCCEEDED(device_->CreateShaderResourceView(tex.Get(), nullptr, srv.GetAddressOf()));
    if (!ok) break;
    context_->UpdateSubresource(tex.Get(), 0, nullptr, map.data + t.offset, t.width * 4, 0);
    context_->GenerateMips(srv.Get());
    m->textures.push_back(std::move(srv));
  }
  if (!ok) {
    error = "not enough graphics memory";
    return nullptr;
  }
  return m;
}

bool ModelRenderer::Fit(const Pose& box, const Vec3& half, const Vec3 eyes[2], View out[2]) {
  const Vec3 center = box.t;
  const Vec3 middle = (eyes[0] + eyes[1]) * 0.5f;
  if ((center - middle).Length() < kNear) return false;
  const Pose plane = Pose::LookRotation(center, (center - middle).Normalized());  // its +Z points to the eyes
  const Vec3 x = Axis(plane, 0), y = Axis(plane, 1), z = Axis(plane, 2);
  for (int e = 0; e < 2; ++e) {
    const Vec3 o = eyes[e] - center;
    const float dist = o.Dot(z);
    float lo[2]{1e9f, 1e9f}, hi[2]{-1e9f, -1e9f};
    for (int c = 0; c < 8; ++c) {
      const Vec3 corner = box.Apply({c & 1 ? half.x : -half.x, c & 2 ? half.y : -half.y, c & 4 ? half.z : -half.z});
      const Vec3 v = corner - eyes[e];
      const float depth = -v.Dot(z);
      if (depth < kNear || dist < kNear) return false;
      const float s = dist / depth;
      const float p[2]{o.Dot(x) + v.Dot(x) * s, o.Dot(y) + v.Dot(y) * s};
      for (int k = 0; k < 2; ++k) lo[k] = std::min(lo[k], p[k]), hi[k] = std::max(hi[k], p[k]);
    }
    View& w = out[e];
    w.eye = eyes[e];
    w.width = (hi[0] - lo[0]) * 1.04f + 0.002f;  // a transparent margin for smooth edges
    w.height = (hi[1] - lo[1]) * 1.04f + 0.002f;
    w.quad = plane;
    w.quad.t = center + x * (0.5f * (lo[0] + hi[0])) + y * (0.5f * (lo[1] + hi[1]));
  }
  return true;
}

bool ModelRenderer::EnsureTarget(Target& t, uint32_t eyeWidth, uint32_t height) {
  if (!InitPipeline()) return false;
  if (t.picture && t.eyeWidth == eyeWidth && t.height == height) return true;
  t = {};
  D3D11_TEXTURE2D_DESC d{};
  d.Width = eyeWidth * 2;
  d.Height = height;
  d.MipLevels = d.ArraySize = 1;
  d.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
  d.SampleDesc.Count = samples_;
  d.BindFlags = D3D11_BIND_RENDER_TARGET;
  bool ok = SUCCEEDED(device_->CreateTexture2D(&d, nullptr, t.color.GetAddressOf())) &&
            SUCCEEDED(device_->CreateRenderTargetView(t.color.Get(), nullptr, t.rtv.GetAddressOf()));
  d.Format = DXGI_FORMAT_D32_FLOAT;
  d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
  ok = ok && SUCCEEDED(device_->CreateTexture2D(&d, nullptr, t.depth.GetAddressOf())) &&
       SUCCEEDED(device_->CreateDepthStencilView(t.depth.Get(), nullptr, t.dsv.GetAddressOf()));
  d.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
  d.SampleDesc.Count = 1;
  d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  ok = ok && SUCCEEDED(device_->CreateTexture2D(&d, nullptr, t.picture.GetAddressOf())) &&
       SUCCEEDED(device_->CreateShaderResourceView(t.picture.Get(), nullptr, t.srv.GetAddressOf()));
  if (!ok) {
    t = {};
    error_ = std::format("cannot create a picture of {}x{}", eyeWidth * 2, height);
    return false;
  }
  t.eyeWidth = eyeWidth;
  t.height = height;
  return true;
}

bool ModelRenderer::Render(const Model& m, const Pose& pose, float scale, const View views[2], const Look& look, Target& t) {
  if (!InitPipeline() || !t.picture) return false;
  ComPtr<ID3DDeviceContextState> previous;
  context1_->SwapDeviceContextState(state_.Get(), previous.GetAddressOf());

  const float clear[4]{};
  context_->ClearRenderTargetView(t.rtv.Get(), clear);
  context_->ClearDepthStencilView(t.dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
  context_->OMSetRenderTargets(1, t.rtv.GetAddressOf(), t.dsv.Get());
  context_->OMSetDepthStencilState(depthState_.Get(), 0);
  context_->RSSetState(raster_.Get());
  context_->IASetInputLayout(layout_.Get());
  context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  const UINT stride = sizeof(model::Vertex), offset = 0;
  context_->IASetVertexBuffers(0, 1, m.vertices.GetAddressOf(), &stride, &offset);
  context_->IASetIndexBuffer(m.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
  context_->VSSetShader(vs_.Get(), nullptr, 0);
  context_->PSSetShader(ps_.Get(), nullptr, 0);
  context_->VSSetConstantBuffers(0, 1, cb_.GetAddressOf());
  context_->PSSetConstantBuffers(0, 1, cb_.GetAddressOf());
  context_->PSSetSamplers(0, 1, sampler_.GetAddressOf());

  bool ok = true;
  for (int e = 0; e < 2 && ok; ++e) {
    const View& v = views[e];
    const Vec3 x = Axis(v.quad, 0), y = Axis(v.quad, 1), z = Axis(v.quad, 2);
    const Vec3 o = v.eye - v.quad.t;  // eye seen from the middle of the quad
    const float dist = o.Dot(z), hw = v.width * 0.5f, hh = v.height * 0.5f;
    // A point p is seen at quad position o.xy + (p - eye).xy * dist / depth, with depth = (eye - p).z;
    // multiplied by depth (= w) this is linear in p.
    const Vec3 rowX = x * (dist / hw) - z * (o.Dot(x) / hw);
    const Vec3 rowY = y * (dist / hh) - z * (o.Dot(y) / hh);
    const Vec3 rowW = z * -1.0f;
    constexpr float kFar = 50.0f;
    const Vec3 rowZ = rowW * (kFar / (kFar - kNear));
    Params p{};
    const auto row = [&](int r, const Vec3& a, float extra) {
      p.clip[r][0] = a.x, p.clip[r][1] = a.y, p.clip[r][2] = a.z;
      p.clip[r][3] = extra - a.Dot(v.eye);
    };
    row(0, rowX, 0);
    row(1, rowY, 0);
    row(2, rowZ, -kNear * kFar / (kFar - kNear));
    row(3, rowW, 0);
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c) p.world[r][c] = pose.r[r][c] * scale;
    p.world[0][3] = pose.t.x, p.world[1][3] = pose.t.y, p.world[2][3] = pose.t.z, p.world[3][3] = 1;
    p.eye[0] = v.eye.x, p.eye[1] = v.eye.y, p.eye[2] = v.eye.z, p.eye[3] = look.highlight;
    p.tint[0] = look.tint[0], p.tint[1] = look.tint[1], p.tint[2] = look.tint[2], p.tint[3] = look.opacity;

    D3D11_MAPPED_SUBRESOURCE map{};
    ok = SUCCEEDED(context_->Map(cb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map));
    if (!ok) break;
    std::memcpy(map.pData, &p, sizeof(p));
    context_->Unmap(cb_.Get(), 0);
    const D3D11_VIEWPORT vp{static_cast<float>(e * t.eyeWidth), 0, static_cast<float>(v.pixelWidth),
                            static_cast<float>(v.pixelHeight), 0, 1};
    context_->RSSetViewports(1, &vp);
    for (const auto& part : m.parts) {
      ID3D11ShaderResourceView* srv = part.texture >= 0 ? m.textures[static_cast<size_t>(part.texture)].Get() : white_.Get();
      context_->PSSetShaderResources(0, 1, &srv);
      context_->DrawIndexed(part.indexCount, part.firstIndex, 0);
    }
  }
  context_->OMSetRenderTargets(0, nullptr, nullptr);
  if (samples_ > 1)
    context_->ResolveSubresource(t.picture.Get(), 0, t.color.Get(), 0, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB);
  else
    context_->CopyResource(t.picture.Get(), t.color.Get());
  context1_->SwapDeviceContextState(previous.Get(), nullptr);
  return ok;
}
