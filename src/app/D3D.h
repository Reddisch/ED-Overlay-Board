#pragma once

#include <Unknwn.h>
#include <d2d1.h>
#include <d3d11.h>
#include <dwrite.h>

#include <winrt/base.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <cstdint>
#include <string>

// Owns the D3D11 device used for capture copies and overlay textures, plus a tiny
// Direct2D/DirectWrite helper to render placeholder/status panels.
class D3D {
 public:
  bool Init(const LUID* gpu = nullptr);  // nullptr = default graphics card
  // New device on another graphics card; everything made with the old one has to be created again.
  // false: not possible, the old device stays in use.
  bool SwitchTo(const LUID& gpu);
  const LUID& Gpu() const { return gpu_; }

  ID3D11Device* Device() const { return device_.get(); }
  ID3D11DeviceContext* Context() const { return context_.get(); }
  const winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice& WinRTDevice() const { return winrtDevice_; }

  winrt::com_ptr<ID3D11Texture2D> CreateTexture(uint32_t w, uint32_t h, const void* bgraPixels = nullptr,
                                                bool renderTarget = false);
  // dst = src * (rgb, alpha); ignoreSrcAlpha: source alpha counts as 1 (captured windows).
  // Same size, dst needs RENDER_TARGET, src SHADER_RESOURCE
  bool CopyTinted(ID3D11Texture2D* dst, ID3D11Texture2D* src, const float rgb[3], float alpha = 1.0f,
                  bool ignoreSrcAlpha = false);
  // Draws src (premultiplied alpha) over dst with its top left corner at (x, y); parts outside are cut off
  bool BlendAt(ID3D11Texture2D* dst, ID3D11Texture2D* src, int x, int y);
  // Kneeboard page in a panel frame (dark panel, chamfered corners, orange outline, header bar with
  // title and page text). pbgra = premultiplied BGRA pixels of the page, w x h.
  winrt::com_ptr<ID3D11Texture2D> CreateFramedTexture(const uint32_t* pbgra, uint32_t w, uint32_t h,
                                                      const std::wstring& title, const std::wstring& pageText);
  winrt::com_ptr<ID3D11Texture2D> CreateTextTexture(const std::wstring& title, const std::wstring& body,
                                                    uint32_t w = 800, uint32_t h = 400);

 private:
  bool Draw(ID3D11Texture2D* dst, ID3D11Texture2D* src, const float cb[8], const D3D11_VIEWPORT& vp,
            ID3D11BlendState* blend);

  winrt::com_ptr<ID3D11Device> device_;
  winrt::com_ptr<ID3D11DeviceContext> context_;
  LUID gpu_{};
  winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice winrtDevice_{nullptr};
  winrt::com_ptr<ID2D1Factory> d2d_;
  winrt::com_ptr<IDWriteFactory> dwrite_;
  bool tintInit_ = false;
  winrt::com_ptr<ID3D11VertexShader> tintVs_;
  winrt::com_ptr<ID3D11PixelShader> tintPs_;
  winrt::com_ptr<ID3D11Buffer> tintCb_;
  winrt::com_ptr<ID3D11BlendState> blendOver_;
};
