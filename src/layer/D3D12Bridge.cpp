#include "D3D12Bridge.h"

#include "Log.h"

#include <d3d11_4.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <filesystem>
#include <format>

namespace {

constexpr size_t kMaxAllocators = 64;
constexpr DWORD kIdleTimeoutMs = 500;

// The DLL from System32, not one with the same name in the game folder: d3d11.dll there may be
// a mod (ED-UP) that would take our helper device for the game's.
template <typename Fn>
Fn SystemFunction(const wchar_t* dll, const char* name) {
  wchar_t dir[MAX_PATH]{};
  if (!GetSystemDirectoryW(dir, MAX_PATH)) return nullptr;
  HMODULE m = LoadLibraryExW((std::filesystem::path(dir) / dll).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  return m ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr;
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* r, UINT subresource, D3D12_RESOURCE_STATES from,
                                  D3D12_RESOURCE_STATES to) {
  D3D12_RESOURCE_BARRIER b{};
  b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  b.Transition.pResource = r;
  b.Transition.Subresource = subresource;
  b.Transition.StateBefore = from;
  b.Transition.StateAfter = to;
  return b;
}

}  // namespace

std::unique_ptr<D3D12Bridge> D3D12Bridge::Create(ID3D12Device* device, ID3D12CommandQueue* queue) {
  std::unique_ptr<D3D12Bridge> b(new D3D12Bridge());
  if (b->Init(device, queue)) return b;
  Log("D3D12 bridge: {}", b->error_);
  return nullptr;
}

D3D12Bridge::~D3D12Bridge() {
  // the command list may still run
  if (fence12_ && event_ && fence12_->GetCompletedValue() < fenceValue_ &&
      SUCCEEDED(fence12_->SetEventOnCompletion(fenceValue_, event_)))
    WaitForSingleObject(event_, kIdleTimeoutMs);
  if (event_) CloseHandle(event_);
}

bool D3D12Bridge::Fail(const char* what, HRESULT hr) {
  error_ = std::format("{} failed (0x{:08X})", what, static_cast<uint32_t>(hr));
  return false;
}

bool D3D12Bridge::Init(ID3D12Device* device, ID3D12CommandQueue* queue) {
  device12_ = device;
  queue_ = queue;
  if (queue->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT) {
    error_ = "the session's command queue is not a direct queue";
    return false;
  }

  // D3D11 device on the same GPU
  const auto createFactory = SystemFunction<decltype(&CreateDXGIFactory1)>(L"dxgi.dll", "CreateDXGIFactory1");
  const auto createDevice = SystemFunction<PFN_D3D11_CREATE_DEVICE>(L"d3d11.dll", "D3D11CreateDevice");
  if (!createFactory || !createDevice) {
    error_ = "cannot load d3d11.dll / dxgi.dll";
    return false;
  }
  ComPtr<IDXGIFactory4> factory;
  HRESULT hr = createFactory(IID_PPV_ARGS(factory.GetAddressOf()));
  if (FAILED(hr)) return Fail("CreateDXGIFactory1", hr);
  ComPtr<IDXGIAdapter> adapter;
  hr = factory->EnumAdapterByLuid(device->GetAdapterLuid(), IID_PPV_ARGS(adapter.GetAddressOf()));
  if (FAILED(hr)) return Fail("EnumAdapterByLuid", hr);
  const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
  ComPtr<ID3D11DeviceContext> context;
  hr = createDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 2,
                    D3D11_SDK_VERSION, device11_.GetAddressOf(), nullptr, context.GetAddressOf());
  if (FAILED(hr)) return Fail("D3D11CreateDevice", hr);
  ComPtr<ID3D11Device5> device5;
  if (FAILED(hr = device11_.As(&device11_1_)) || FAILED(hr = device11_.As(&device5)) ||
      FAILED(hr = context.As(&context11_)))
    return Fail("D3D11.4 interfaces", hr);

  // one fence, seen by both
  hr = device->CreateFence(0, D3D12_FENCE_FLAG_SHARED, IID_PPV_ARGS(fence12_.GetAddressOf()));
  if (FAILED(hr)) return Fail("CreateFence", hr);
  HANDLE h = nullptr;
  hr = device->CreateSharedHandle(fence12_.Get(), nullptr, GENERIC_ALL, nullptr, &h);
  if (FAILED(hr)) return Fail("CreateSharedHandle (fence)", hr);
  hr = device5->OpenSharedFence(h, IID_PPV_ARGS(fence11_.GetAddressOf()));
  CloseHandle(h);
  if (FAILED(hr)) return Fail("OpenSharedFence", hr);

  event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  if (!event_) return Fail("CreateEvent", HRESULT_FROM_WIN32(GetLastError()));
  Allocator* a = FreeAllocator();
  if (!a) return false;
  hr = device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, a->allocator.Get(), nullptr,
                                 IID_PPV_ARGS(list_.GetAddressOf()));
  if (FAILED(hr)) return Fail("CreateCommandList", hr);
  list_->Close();
  return true;
}

D3D12Bridge::Allocator* D3D12Bridge::FreeAllocator() {
  const uint64_t done = fence12_->GetCompletedValue();
  for (auto& a : allocators_)
    if (a.busyUntil <= done) return &a;
  if (allocators_.size() >= kMaxAllocators) {
    error_ = "the GPU does not finish our copies";
    return nullptr;
  }
  Allocator a;
  const HRESULT hr =
      device12_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(a.allocator.GetAddressOf()));
  if (FAILED(hr)) {
    Fail("CreateCommandAllocator", hr);
    return nullptr;
  }
  allocators_.push_back(std::move(a));
  return &allocators_.back();
}

bool D3D12Bridge::CreateTransfer(uint32_t width, uint32_t height, DXGI_FORMAT format, Transfer& t) {
  t = {};
  D3D11_TEXTURE2D_DESC d{};
  d.Width = width;
  d.Height = height;
  d.MipLevels = 1;
  d.ArraySize = 1;
  d.Format = format;
  d.SampleDesc.Count = 1;
  d.Usage = D3D11_USAGE_DEFAULT;
  d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
  d.MiscFlags = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
  HRESULT hr = device11_->CreateTexture2D(&d, nullptr, t.tex11.GetAddressOf());
  if (FAILED(hr)) return Fail("CreateTexture2D (shared)", hr);
  ComPtr<IDXGIResource1> res;
  HANDLE h = nullptr;
  if (SUCCEEDED(hr = t.tex11.As(&res)))
    hr = res->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &h);
  if (FAILED(hr)) return Fail("CreateSharedHandle (texture)", hr);
  hr = device12_->OpenSharedHandle(h, IID_PPV_ARGS(t.tex12.GetAddressOf()));
  CloseHandle(h);
  if (FAILED(hr)) return Fail("OpenSharedHandle (texture)", hr);
  return true;
}

bool D3D12Bridge::Begin11() {
  if (fenceValue_ == 0) return true;
  const HRESULT hr = context11_->Wait(fence11_.Get(), fenceValue_);  // on the GPU, after the last D3D12 copy
  return SUCCEEDED(hr) || Fail("ID3D11DeviceContext4::Wait", hr);
}

bool D3D12Bridge::End11() {
  const HRESULT hr = context11_->Signal(fence11_.Get(), fenceValue_ + 1);
  if (FAILED(hr)) return Fail("ID3D11DeviceContext4::Signal", hr);
  ++fenceValue_;
  context11_->Flush();  // the D3D12 queue may wait for it
  return true;
}

bool D3D12Bridge::CopyToImage(Transfer& t, ID3D12Resource* image) { return End11() && Copy(image, 0, t, true); }

bool D3D12Bridge::CopyFromImage(ID3D12Resource* image, uint32_t arrayIndex, Transfer& t) {
  return Copy(image, arrayIndex * image->GetDesc().MipLevels, t, false);
}

bool D3D12Bridge::Copy(ID3D12Resource* image, uint32_t subresource, Transfer& t, bool toImage) {
  Allocator* a = FreeAllocator();
  if (!a) return false;
  HRESULT hr = a->allocator->Reset();
  if (FAILED(hr)) return Fail("command allocator Reset", hr);
  hr = list_->Reset(a->allocator.Get(), nullptr);
  if (FAILED(hr)) return Fail("command list Reset", hr);

  const D3D12_RESOURCE_STATES state = toImage ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_COPY_SOURCE;
  D3D12_TEXTURE_COPY_LOCATION img{}, tex{};
  img.pResource = image;
  img.Type = tex.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  img.SubresourceIndex = subresource;
  tex.pResource = t.tex12.Get();  // COMMON, promoted to the copy state for this command list
  auto before = Transition(image, subresource, D3D12_RESOURCE_STATE_RENDER_TARGET, state);
  list_->ResourceBarrier(1, &before);
  list_->CopyTextureRegion(toImage ? &img : &tex, 0, 0, 0, toImage ? &tex : &img, nullptr);
  auto after = Transition(image, subresource, state, D3D12_RESOURCE_STATE_RENDER_TARGET);
  list_->ResourceBarrier(1, &after);
  hr = list_->Close();
  if (FAILED(hr)) return Fail("command list Close", hr);

  // after the last D3D11 step, and before the next one
  if (fenceValue_ > 0 && FAILED(hr = queue_->Wait(fence12_.Get(), fenceValue_)))
    return Fail("ID3D12CommandQueue::Wait", hr);
  ID3D12CommandList* lists[] = {list_.Get()};
  queue_->ExecuteCommandLists(1, lists);
  // busy until the signal below, also if it fails (then never reused)
  a->busyUntil = t.lastUse = fenceValue_ + 1;
  hr = queue_->Signal(fence12_.Get(), fenceValue_ + 1);
  if (FAILED(hr)) return Fail("ID3D12CommandQueue::Signal", hr);
  ++fenceValue_;
  return true;
}

void D3D12Bridge::WaitIdle(const Transfer& t) {
  if (t.lastUse == 0 || fence12_->GetCompletedValue() >= t.lastUse) return;
  ResetEvent(event_);
  if (FAILED(fence12_->SetEventOnCompletion(t.lastUse, event_))) return;
  if (WaitForSingleObject(event_, kIdleTimeoutMs) != WAIT_OBJECT_0)
    Log("D3D12 bridge: the GPU still uses a window texture after {} ms", kIdleTimeoutMs);
}
