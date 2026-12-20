#pragma once

#include "XrIncludes.h"

#include <memory>
#include <mutex>
#include <string>
#include <vector>

// Lets the overlay run in a Direct3D 12 session (the game uses D3D12, or a layer above us, e.g.
// frame generation, converted the session). The overlay keeps working with D3D11 on a device of
// its own on the same GPU; a finished picture goes through a shared texture and is copied into
// the OpenXR swapchain image on the session's D3D12 queue. The spectator mirror goes the other
// way: the game's eye picture is copied into a shared texture that D3D11 reads.
// One shared fence keeps both in order: every step waits for the one before it.
class D3D12Bridge {
 public:
  // A texture both APIs see: one writes into it, the other one reads from it.
  struct Transfer {
    ComPtr<ID3D11Texture2D> tex11;
    ComPtr<ID3D12Resource> tex12;
    uint64_t lastUse = 0;  // fence value after the last copy
  };

  // nullptr when the bridge cannot be set up (reason in the log)
  static std::unique_ptr<D3D12Bridge> Create(ID3D12Device* device, ID3D12CommandQueue* queue);
  ~D3D12Bridge();
  D3D12Bridge(const D3D12Bridge&) = delete;
  D3D12Bridge& operator=(const D3D12Bridge&) = delete;

  ID3D11Device* Device11() const { return device11_.Get(); }

  // Hold this from Begin11 to CopyToImage / End11 and around the other calls: the game may
  // release its swapchain images on another thread than the one that ends the frame.
  std::unique_lock<std::mutex> Lock() { return std::unique_lock(mutex_); }

  bool CreateTransfer(uint32_t width, uint32_t height, DXGI_FORMAT format, Transfer& t);
  // Call before D3D11 uses a transfer texture ...
  bool Begin11();
  // ... and after it, when D3D12 does not continue with CopyToImage.
  bool End11();
  // After D3D11 has written: copies the texture into `image` (in RENDER_TARGET state, as OpenXR defines it).
  bool CopyToImage(Transfer& t, ID3D12Resource* image);
  // Copies one slice of the game's image (in RENDER_TARGET state, not yet released to the
  // runtime) into the texture.
  bool CopyFromImage(ID3D12Resource* image, uint32_t arrayIndex, Transfer& t);
  // Waits until the GPU no longer uses the texture (before it or the swapchain is destroyed).
  void WaitIdle(const Transfer& t);

  const std::string& Error() const { return error_; }

 private:
  struct Allocator {
    ComPtr<ID3D12CommandAllocator> allocator;
    uint64_t busyUntil = 0;
  };

  D3D12Bridge() = default;
  bool Init(ID3D12Device* device, ID3D12CommandQueue* queue);
  bool Fail(const char* what, HRESULT hr);
  Allocator* FreeAllocator();
  // Copies between an OpenXR image (put back into RENDER_TARGET) and a transfer texture.
  bool Copy(ID3D12Resource* image, uint32_t subresource, Transfer& t, bool toImage);

  std::mutex mutex_;

  ComPtr<ID3D12Device> device12_;
  ComPtr<ID3D12CommandQueue> queue_;
  ComPtr<ID3D12Fence> fence12_;
  ComPtr<ID3D12GraphicsCommandList> list_;
  std::vector<Allocator> allocators_;

  ComPtr<ID3D11Device> device11_;
  ComPtr<ID3D11Device1> device11_1_;
  ComPtr<ID3D11DeviceContext4> context11_;
  ComPtr<ID3D11Fence> fence11_;

  HANDLE event_ = nullptr;
  uint64_t fenceValue_ = 0;  // last value a signal was queued for (one timeline for both APIs)
  std::string error_;
};
