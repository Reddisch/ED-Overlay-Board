#include "D3D.h"

#include "Log.h"
#include "Util.h"

#include <d3d11_4.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <windows.graphics.directx.direct3d11.interop.h>

bool D3D::Init(const LUID* gpu) {
  winrt::com_ptr<IDXGIAdapter> adapter;
  if (gpu) {
    winrt::com_ptr<IDXGIFactory4> factory;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory4), factory.put_void());
    if (SUCCEEDED(hr)) hr = factory->EnumAdapterByLuid(*gpu, __uuidof(IDXGIAdapter), adapter.put_void());
    if (FAILED(hr)) {
      Log("D3D11: graphics card not found: 0x{:08X}", static_cast<uint32_t>(hr));
      return false;
    }
  }

  const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
  HRESULT hr = D3D11CreateDevice(adapter.get(), adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, static_cast<UINT>(std::size(levels)),
                                 D3D11_SDK_VERSION, device_.put(), nullptr, context_.put());
  if (FAILED(hr)) {
    Log("D3D11CreateDevice failed: 0x{:08X}", static_cast<uint32_t>(hr));
    return false;
  }

  if (auto mt = device_.try_as<ID3D11Multithread>()) mt->SetMultithreadProtected(TRUE);

  auto dxgiDevice = device_.as<IDXGIDevice>();
  adapter = nullptr;
  if (SUCCEEDED(dxgiDevice->GetAdapter(adapter.put()))) {
    DXGI_ADAPTER_DESC desc{};
    adapter->GetDesc(&desc);
    gpu_ = desc.AdapterLuid;
    Log("D3D11: using graphics card \"{}\"", WideToUtf8(desc.Description));
  }
  winrt::com_ptr<::IInspectable> inspectable;
  hr = CreateDirect3D11DeviceFromDXGIDevice(dxgiDevice.get(), inspectable.put());
  if (FAILED(hr)) {
    Log("CreateDirect3D11DeviceFromDXGIDevice failed: 0x{:08X}", static_cast<uint32_t>(hr));
    return false;
  }
  winrtDevice_ = inspectable.as<winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice>();

  D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.put());
  DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dwrite_.put()));
  return true;
}

bool D3D::SwitchTo(const LUID& gpu) {
  D3D next;
  if (!next.Init(&gpu)) return false;
  *this = std::move(next);
  return true;
}

winrt::com_ptr<ID3D11Texture2D> D3D::CreateTexture(uint32_t w, uint32_t h, const void* bgraPixels, bool renderTarget) {
  D3D11_TEXTURE2D_DESC d{};
  d.Width = w;
  d.Height = h;
  d.MipLevels = 1;
  d.ArraySize = 1;
  d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  d.SampleDesc.Count = 1;
  d.Usage = D3D11_USAGE_DEFAULT;
  d.BindFlags = D3D11_BIND_SHADER_RESOURCE | (renderTarget ? D3D11_BIND_RENDER_TARGET : 0u);
  d.MiscFlags = 0;

  D3D11_SUBRESOURCE_DATA init{bgraPixels, w * 4, 0};
  winrt::com_ptr<ID3D11Texture2D> tex;
  HRESULT hr = device_->CreateTexture2D(&d, bgraPixels ? &init : nullptr, tex.put());
  if (FAILED(hr)) {
    Log("CreateTexture2D {}x{} failed: 0x{:08X}", w, h, static_cast<uint32_t>(hr));
    return nullptr;
  }
  return tex;
}

namespace {
// Full-screen triangle; the pixel shader multiplies the color channels and the alpha
// (unpremultiplied: the layer submits these quads with UNPREMULTIPLIED_ALPHA).
constexpr char kTintHlsl[] = R"(
cbuffer Tint : register(b0) { float4 tint; float4 opts; };  // opts.x = 1: ignore source alpha, opts.yz: position in dst
Texture2D<float4> src : register(t0);
float4 vs(uint id : SV_VertexID) : SV_Position {
  float2 uv = float2((id << 1) & 2, id & 2);
  return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}
float4 ps(float4 pos : SV_Position) : SV_Target {
  float4 c = src.Load(int3(pos.xy - opts.yz, 0));
  return float4(c.rgb * tint.rgb, lerp(c.a, 1, opts.x) * tint.a);
}
)";

winrt::com_ptr<ID3DBlob> Compile(const char* entry, const char* target) {
  winrt::com_ptr<ID3DBlob> code, errors;
  HRESULT hr = D3DCompile(kTintHlsl, sizeof(kTintHlsl) - 1, "tint", nullptr, nullptr, entry, target,
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, code.put(), errors.put());
  if (FAILED(hr)) {
    Log("Tint shader {}: compile failed 0x{:08X} {}", entry, static_cast<uint32_t>(hr),
        errors ? static_cast<const char*>(errors->GetBufferPointer()) : "");
    return nullptr;
  }
  return code;
}
}  // namespace

bool D3D::CopyTinted(ID3D11Texture2D* dst, ID3D11Texture2D* src, const float rgb[3], float alpha,
                     bool ignoreSrcAlpha) {
  D3D11_TEXTURE2D_DESC d{};
  dst->GetDesc(&d);
  const float cb[8] = {rgb[0], rgb[1], rgb[2], alpha, ignoreSrcAlpha ? 1.0f : 0.0f, 0, 0, 0};
  return Draw(dst, src, cb, {0, 0, static_cast<float>(d.Width), static_cast<float>(d.Height), 0, 1}, nullptr);
}

bool D3D::BlendAt(ID3D11Texture2D* dst, ID3D11Texture2D* src, int x, int y) {
  if (!blendOver_) {
    D3D11_BLEND_DESC bd{};
    auto& rt = bd.RenderTarget[0];
    rt.BlendEnable = TRUE;
    rt.SrcBlend = rt.SrcBlendAlpha = D3D11_BLEND_ONE;
    rt.DestBlend = rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device_->CreateBlendState(&bd, blendOver_.put()))) return false;
  }
  D3D11_TEXTURE2D_DESC d{};
  src->GetDesc(&d);
  const float fx = static_cast<float>(x), fy = static_cast<float>(y);
  const float cb[8] = {1, 1, 1, 1, 0, fx, fy, 0};
  return Draw(dst, src, cb, {fx, fy, static_cast<float>(d.Width), static_cast<float>(d.Height), 0, 1},
              blendOver_.get());
}

bool D3D::Draw(ID3D11Texture2D* dst, ID3D11Texture2D* src, const float cb[8], const D3D11_VIEWPORT& vp,
               ID3D11BlendState* blend) {
  if (!tintInit_) {
    tintInit_ = true;
    auto vs = Compile("vs", "vs_5_0");
    auto ps = Compile("ps", "ps_5_0");
    if (vs) device_->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, tintVs_.put());
    if (ps) device_->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, tintPs_.put());
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = 32;
    bd.Usage = D3D11_USAGE_DEFAULT;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    device_->CreateBuffer(&bd, nullptr, tintCb_.put());
  }
  if (!tintVs_ || !tintPs_ || !tintCb_) return false;

  winrt::com_ptr<ID3D11ShaderResourceView> srv;
  winrt::com_ptr<ID3D11RenderTargetView> rtv;
  if (FAILED(device_->CreateShaderResourceView(src, nullptr, srv.put()))) return false;
  if (FAILED(device_->CreateRenderTargetView(dst, nullptr, rtv.put()))) return false;

  auto* ctx = context_.get();
  ctx->UpdateSubresource(tintCb_.get(), 0, nullptr, cb, 0, 0);

  ID3D11RenderTargetView* rtvs[] = {rtv.get()};
  ID3D11ShaderResourceView* srvs[] = {srv.get()};
  ID3D11Buffer* cbs[] = {tintCb_.get()};
  ctx->ClearState();
  ctx->OMSetRenderTargets(1, rtvs, nullptr);
  ctx->OMSetBlendState(blend, nullptr, 0xFFFFFFFF);
  ctx->RSSetViewports(1, &vp);
  ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  ctx->VSSetShader(tintVs_.get(), nullptr, 0);
  ctx->PSSetShader(tintPs_.get(), nullptr, 0);
  ctx->PSSetShaderResources(0, 1, srvs);
  ctx->PSSetConstantBuffers(0, 1, cbs);
  ctx->Draw(3, 0);
  ctx->ClearState();  // unbind src/dst (ImGui sets its whole state itself)
  return true;
}

winrt::com_ptr<ID3D11Texture2D> D3D::CreateFramedTexture(const uint32_t* pbgra, uint32_t w, uint32_t h,
                                                         const std::wstring& title, const std::wstring& pageText) {
  if (!d2d_ || !dwrite_) return nullptr;
  // all sizes follow the page size, so the frame looks the same for small and large pictures
  const float u = std::max(6.0f, static_cast<float>(std::max(w, h)) / 100.0f);
  const float border = std::round(2.0f * u);  // panel edge around the picture
  const float header = std::round(6.0f * u);  // header bar (inside the panel, above the picture)
  const float cut = 3.0f * u;                 // chamfered corners
  const float line = std::max(2.0f, std::round(0.35f * u));
  const uint32_t W = w + 2 * static_cast<uint32_t>(border);
  const uint32_t H = h + 2 * static_cast<uint32_t>(border) + static_cast<uint32_t>(header);
  auto tex = CreateTexture(W, H, nullptr, true);
  if (!tex) return nullptr;

  auto surface = tex.as<IDXGISurface>();
  auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                                            96.0f, 96.0f);
  winrt::com_ptr<ID2D1RenderTarget> rt;
  if (FAILED(d2d_->CreateDxgiSurfaceRenderTarget(surface.get(), &props, rt.put()))) return nullptr;

  winrt::com_ptr<ID2D1Bitmap> page;
  if (FAILED(rt->CreateBitmap(D2D1::SizeU(w, h), pbgra, w * 4,
                              D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                                                       D2D1_ALPHA_MODE_PREMULTIPLIED)),
                              page.put())))
    return nullptr;

  // outline of a panel with the top-left and bottom-right corners cut off (inset by `in`)
  auto chamfered = [&](float x0, float y0, float x1, float y1, float c) {
    winrt::com_ptr<ID2D1PathGeometry> g;
    d2d_->CreatePathGeometry(g.put());
    winrt::com_ptr<ID2D1GeometrySink> s;
    if (!g || FAILED(g->Open(s.put()))) return g;
    s->BeginFigure({x0 + c, y0}, D2D1_FIGURE_BEGIN_FILLED);
    const D2D1_POINT_2F pts[] = {{x1, y0}, {x1, y1 - c}, {x1 - c, y1}, {x0, y1}, {x0, y0 + c}};
    s->AddLines(pts, static_cast<UINT32>(std::size(pts)));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
    s->Close();
    return g;
  };

  winrt::com_ptr<ID2D1SolidColorBrush> panel, orange, dim, dark;
  rt->CreateSolidColorBrush(D2D1::ColorF(0.035f, 0.04f, 0.055f, 1.0f), panel.put());
  rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.55f, 0.1f, 1.0f), orange.put());
  rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.55f, 0.1f, 0.45f), dim.put());
  rt->CreateSolidColorBrush(D2D1::ColorF(0.08f, 0.08f, 0.1f, 1.0f), dark.put());
  winrt::com_ptr<IDWriteTextFormat> titleFmt, pageFmt;
  const float fontSize = header * 0.52f;
  dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                            DWRITE_FONT_STRETCH_NORMAL, fontSize, L"", titleFmt.put());
  dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                            DWRITE_FONT_STRETCH_NORMAL, fontSize, L"", pageFmt.put());
  for (auto* f : {titleFmt.get(), pageFmt.get()})
    if (f) {
      f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
      f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
  if (pageFmt) pageFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
  if (titleFmt) {  // cut a too long title with "..."
    DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    winrt::com_ptr<IDWriteInlineObject> ellipsis;
    dwrite_->CreateEllipsisTrimmingSign(titleFmt.get(), ellipsis.put());
    titleFmt->SetTrimming(&trim, ellipsis.get());
  }

  const float fw = static_cast<float>(W), fh = static_cast<float>(H);
  const float half = line * 0.5f;
  auto outer = chamfered(half, half, fw - half, fh - half, cut);
  // header bar: inside the outline, same chamfer at the top left
  const float hx0 = line * 2.0f, hy0 = line * 2.0f, hx1 = fw - line * 2.0f, hy1 = border + header - line;
  auto bar = chamfered(hx0, hy0, hx1, hy1 + cut, cut - line * 1.5f);  // bottom corner falls below the clip

  std::wstring upper = title;
  if (!upper.empty()) CharUpperBuffW(upper.data(), static_cast<DWORD>(upper.size()));

  rt->BeginDraw();
  rt->Clear(D2D1::ColorF(0, 0, 0, 0));
  if (outer) rt->FillGeometry(outer.get(), panel.get());
  if (bar) {
    rt->PushAxisAlignedClip(D2D1::RectF(0, 0, fw, hy1), D2D1_ANTIALIAS_MODE_ALIASED);
    rt->FillGeometry(bar.get(), orange.get());
    rt->PopAxisAlignedClip();
  }
  const float tx0 = hx0 + cut, tx1 = hx1 - u * 1.5f;
  const float pageW = fontSize * 0.6f * static_cast<float>(pageText.size() + 1);
  if (titleFmt)
    rt->DrawTextW(upper.c_str(), static_cast<UINT32>(upper.size()), titleFmt.get(),
                  D2D1::RectF(tx0, hy0, std::max(tx0, tx1 - pageW - u), hy1), dark.get(),
                  D2D1_DRAW_TEXT_OPTIONS_CLIP);
  if (pageFmt && !pageText.empty())
    rt->DrawTextW(pageText.c_str(), static_cast<UINT32>(pageText.size()), pageFmt.get(),
                  D2D1::RectF(tx1 - pageW, hy0, tx1, hy1), dark.get());

  // the page itself (1:1 pixels) with a thin line around it
  const D2D1_RECT_F img = D2D1::RectF(border, border + header, border + static_cast<float>(w),
                                      border + header + static_cast<float>(h));
  rt->DrawBitmap(page.get(), img, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
  const float g = std::max(1.0f, std::round(u * 0.15f));
  rt->DrawRectangle(D2D1::RectF(img.left - g, img.top - g, img.right + g, img.bottom + g), dim.get(), g);

  // corner marks at the two square corners (top right, bottom left), like on the HUD panels
  const float m = 4.0f * u, mw = line * 1.6f;
  if (outer) rt->DrawGeometry(outer.get(), orange.get(), line);
  rt->FillRectangle(D2D1::RectF(0, fh - m, mw, fh), orange.get());
  rt->FillRectangle(D2D1::RectF(0, fh - mw, m, fh), orange.get());
  rt->FillRectangle(D2D1::RectF(fw - mw, 0, fw, m), orange.get());
  rt->FillRectangle(D2D1::RectF(fw - m, 0, fw, mw), orange.get());
  if (FAILED(rt->EndDraw())) return nullptr;
  return tex;
}

winrt::com_ptr<ID3D11Texture2D> D3D::CreateTextTexture(const std::wstring& title, const std::wstring& body, uint32_t w,
                                                       uint32_t h) {
  auto tex = CreateTexture(w, h, nullptr, true);
  if (!tex || !d2d_ || !dwrite_) return tex;

  auto surface = tex.as<IDXGISurface>();
  auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
  winrt::com_ptr<ID2D1RenderTarget> rt;
  if (FAILED(d2d_->CreateDxgiSurfaceRenderTarget(surface.get(), &props, rt.put()))) return tex;

  winrt::com_ptr<ID2D1SolidColorBrush> orange, text;
  rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.55f, 0.1f), orange.put());
  rt->CreateSolidColorBrush(D2D1::ColorF(0.88f, 0.88f, 0.9f), text.put());

  winrt::com_ptr<IDWriteTextFormat> titleFmt, bodyFmt;
  dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                            DWRITE_FONT_STRETCH_NORMAL, h * 0.11f, L"", titleFmt.put());
  dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                            DWRITE_FONT_STRETCH_NORMAL, h * 0.065f, L"", bodyFmt.put());

  const float fw = static_cast<float>(w), fh = static_cast<float>(h);
  rt->BeginDraw();
  rt->Clear(D2D1::ColorF(0.05f, 0.05f, 0.07f, 1.0f));
  rt->DrawRectangle(D2D1::RectF(4, 4, fw - 4, fh - 4), orange.get(), 4.0f);
  if (titleFmt)
    rt->DrawTextW(title.c_str(), static_cast<UINT32>(title.size()), titleFmt.get(),
                  D2D1::RectF(fw * 0.04f, fh * 0.06f, fw * 0.96f, fh * 0.3f), orange.get());
  if (bodyFmt)
    rt->DrawTextW(body.c_str(), static_cast<UINT32>(body.size()), bodyFmt.get(),
                  D2D1::RectF(fw * 0.04f, fh * 0.32f, fw * 0.96f, fh * 0.94f), text.get());
  rt->EndDraw();
  return tex;
}
