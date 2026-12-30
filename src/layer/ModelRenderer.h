#pragma once

#include "ModelIpc.h"
#include "XrIncludes.h"

#include <memory>
#include <string>
#include <vector>

// Draws 3D models. A model is shown by two quad layers, one per eye, that lie in the same plane
// through its middle: each shows the model exactly as this eye sees it through that plane, like a
// window. So it has real depth and can be looked at from all sides, but needs no layer of the size
// of the whole view, and the compositor corrects late head movements as for every other quad.
//
// Runs on the game's immediate context; its pipeline state is saved and restored (as in Mirror).
class ModelRenderer {
 public:
  struct Model {
    ComPtr<ID3D11Buffer> vertices, indices;
    std::vector<model::Part> parts;
    std::vector<ComPtr<ID3D11ShaderResourceView>> textures;
    float size[3]{};
  };
  // Both eyes side by side (left eye = left half): multisampled, and the finished picture (premultiplied alpha)
  struct Target {
    uint32_t eyeWidth = 0, height = 0;
    ComPtr<ID3D11Texture2D> color, depth, picture;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
    ComPtr<ID3D11ShaderResourceView> srv;
  };
  struct View {  // of one eye, see Fit
    Vec3 eye;
    Pose quad;
    float width = 0, height = 0;
    uint32_t pixelWidth = 0, pixelHeight = 0;  // used part of this eye's half, from its top left corner
  };
  struct Look {
    float tint[3]{1, 1, 1};
    float opacity = 1.0f;
    float highlight = 0.0f;  // glowing outline while pointed at / held
  };

  ModelRenderer(ID3D11Device* device, ID3D11DeviceContext* context);
  ModelRenderer(const ModelRenderer&) = delete;
  ModelRenderer& operator=(const ModelRenderer&) = delete;

  // Loads what the app has put into shared memory; nullptr: see `error`
  std::unique_ptr<Model> Open(const std::wstring& mapping, std::string& error);

  // The quads for a box (half extents, `box` = its pose) seen by two eyes. False when an eye is inside
  // of the box or almost touches it.
  static bool Fit(const Pose& box, const Vec3& half, const Vec3 eyes[2], View out[2]);

  bool EnsureTarget(Target& t, uint32_t eyeWidth, uint32_t height);
  // pose, scale: from the model's own coordinates (meters)
  bool Render(const Model& m, const Pose& pose, float scale, const View views[2], const Look& look, Target& t);

  const std::string& Error() const { return error_; }

 private:
  bool InitPipeline();

  ComPtr<ID3D11Device> device_;
  ComPtr<ID3D11Device1> device1_;
  ComPtr<ID3D11DeviceContext> context_;
  ComPtr<ID3D11DeviceContext1> context1_;
  bool tried_ = false, ok_ = false;
  UINT samples_ = 1;
  ComPtr<ID3DDeviceContextState> state_;
  ComPtr<ID3D11VertexShader> vs_;
  ComPtr<ID3D11PixelShader> ps_;
  ComPtr<ID3D11InputLayout> layout_;
  ComPtr<ID3D11Buffer> cb_;
  ComPtr<ID3D11SamplerState> sampler_;
  ComPtr<ID3D11RasterizerState> raster_;
  ComPtr<ID3D11DepthStencilState> depthState_;
  ComPtr<ID3D11ShaderResourceView> white_;
  std::string error_;
};
