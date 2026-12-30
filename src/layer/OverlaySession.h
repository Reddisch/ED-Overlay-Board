#pragma once

#include "D3D12Bridge.h"
#include "GazeIpc.h"
#include "PoseIpc.h"
#include "Input.h"
#include "Ipc.h"
#include "Log.h"
#include "Mirror.h"
#include "ModelRenderer.h"
#include "XrIncludes.h"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// Everything the layer does for one XrSession of the game: reads the companion app's
// shared state, copies the shared window textures into OpenXR swapchains, handles
// grabbing/resizing, and appends quad layers in xrEndFrame.
class OverlaySession {
 public:
  struct Params {
    const NextDispatch* next;
    XrInstance instance;
    XrSystemId system;
    XrSession session;
    ID3D11Device* device;         // D3D11 session: the game's device
    ID3D12Device* device12;       // D3D12 session: device + queue, `device` is null
    ID3D12CommandQueue* queue12;
    InputActions* actions;
    bool handTracking;
    bool colorScaleBias;
    std::string runtimeName;
    std::string appName;
  };

  explicit OverlaySession(const Params& p);
  ~OverlaySession();
  OverlaySession(const OverlaySession&) = delete;
  OverlaySession& operator=(const OverlaySession&) = delete;

  XrSession Handle() const { return session_; }
  XrResult EndFrame(const XrFrameEndInfo* info);
  // The runtime moved the LOCAL space (initialization finished, system recenter, ...).
  void OnLocalSpaceChanged() {
    recenterPending_ = true;
    Log("LOCAL reference space changed by the runtime - recentering");
  }

  // The game's own swapchains (hooked calls): the spectator mirror reads its eye picture.
  void OnSwapchainCreated(XrSwapchain sc, const XrSwapchainCreateInfo& info);
  void OnSwapchainImages(XrSwapchain sc, const XrSwapchainImageD3D11KHR* images, uint32_t count);
  void OnSwapchainImages(XrSwapchain sc, const XrSwapchainImageD3D12KHR* images, uint32_t count);
  void OnSwapchainAcquired(XrSwapchain sc, uint32_t index);
  void OnSwapchainReleasing(XrSwapchain sc);  // before the runtime gets the image
  void OnSwapchainReleased(XrSwapchain sc);
  void OnSwapchainDestroyed(XrSwapchain sc);

 private:
  struct Swapchain {
    XrSwapchain handle = XR_NULL_HANDLE;
    uint32_t width = 0, height = 0;
    std::vector<ID3D11Texture2D*> images;
    std::vector<ID3D12Resource*> images12;  // D3D12 session: these instead, written through `transfer`
    D3D12Bridge::Transfer transfer;
    ComPtr<ID3D11ShaderResourceView> srv;  // static swapchains: same pixels for the spectator mirror
  };
  struct GameSwapchain {
    int64_t format = 0;
    std::vector<ID3D11Texture2D*> images;
    std::vector<ID3D12Resource*> images12;  // D3D12 session: these instead
    std::deque<uint32_t> acquired;  // acquired, not yet released (FIFO)
    int64_t released = -1;          // last released image = the one submitted with the frame
  };

  struct Win {
    bool active = false, visible = false, locked = false, opaque = true;
    bool lookToShow = false;
    bool gazeShown = true;  // currently looked at (or lookToShow disabled)
    bool interactive = false;  // the VR menu (visible even while all windows are hidden, follows the head)
    bool mouse = false;        // trigger/pinch act as a mouse (VR menu, clickable programs)
    bool pointerDot = true;    // draw the pointer dot while aiming at it
    float headerFraction = 0.0f;
    bool summonPending = false;
    bool followValid = false;  // VR menu: followDir is set (reset while hidden -> snaps in front)
    Vec3 followDir;            // smoothed view direction the VR menu sits on
    bool following = false;    // head aim: catching up with the view (looked clearly beside the menu)
    bool pointerActive = false;
    float pointerX = 0, pointerY = 0;
    uint32_t pendingDown = 0, pendingUp = 0;
    float pendingWheel = 0, pendingWheelX = 0;
    bool keyboardFocus = false;
    float opacity = 1.0f;
    uint32_t effect = 0;  // ipc::ShowEffect
    float anim = 0.0f;    // 0 = hidden .. 1 = fully shown (show / hide animation)
    std::string name;
    uint32_t texW = 0, texH = 0, texGen = 0, contentVersion = 0;

    Pose rel;
    float width = 0.5f;
    uint32_t appPlacementSerial = 0;
    bool placementDirty = false;

    bool clickPending = false;
    float clickX = 0, clickY = 0;

    ComPtr<ID3D11Texture2D> shared;
    ComPtr<IDXGIKeyedMutex> keyedMutex;
    uint32_t openedGen = 0;
    // Pre-filtered copy with a full mip chain: we submit the level that matches the size the
    // window has on the display, so the compositor never minifies by more than 2x (no shimmer).
    ComPtr<ID3D11Texture2D> mipTex;
    ComPtr<ID3D11ShaderResourceView> mipSrv;
    uint32_t mipW = 0, mipH = 0, mipLevels = 1;
    uint32_t mipVersion = 0;  // contentVersion currently in mipTex
    int level = 0;            // mip level shown in the swapchain
    bool swapchainDirty = true;

    Swapchain swapchain;
    uint32_t copiedVersion = 0;
    bool hasImage = false;
    bool lockedMessageShown = false;
    std::string status;  // last logged state (diagnostics)

    // 3D model instead of a flat picture: drawn for each eye, both side by side in one swapchain
    uint32_t modelGen = 0, openedModelGen = 0;
    float modelTint[4]{1, 1, 1, 1};
    std::unique_ptr<ModelRenderer::Model> model;
    ModelRenderer::Target modelTarget;
    ModelRenderer::View modelViews[2];
    Swapchain modelSwapchain;
    bool modelDrawn = false;  // modelSwapchain and modelViews belong to this frame
    float ModelScale() const { return model ? width / model->size[0] : 0.0f; }
    Vec3 ModelHalf() const {
      const float s = 0.5f * ModelScale();
      return model ? Vec3{model->size[0] * s, model->size[1] * s, model->size[2] * s} : Vec3{};
    }

    float Height() const {
      if (modelGen) return model ? model->size[1] * ModelScale() : 0;
      return mipW ? width * static_cast<float>(mipH) / static_cast<float>(mipW) : 0;
    }
  };

  struct Grab {
    int window = -1;
    Pose offset;  // window pose in pointer space
    bool primary = false;
    // for "quick pinch = click" with hand tracking
    double startTime = 0;
    Vec3 startPointer;
    Pose startRel;
    float startWidth = 0;
    Vec3 startLocal;
    bool bySelect = false;  // started with the trigger (grab zone) -> held by the trigger
    bool zone = false;      // started on the grab zone -> never a click
  };
  struct Hover {
    int window = -1;
    float distance = 0;
    Vec3 local;           // hit point in window space
    bool inside = false;  // on the window itself (not on the grab margin around it)
    bool zone = false;    // grab zone: margin around the window or the header bar of a panel
  };

  void Init();
  void SyncIpc();
  void ResetWindows();
  void UpdateHead(XrTime time);
  void UpdateGaze();
  void PublishGaze();  // for other programs: which window is looked at (GazeIpc.h)
  void PublishPoses();  // for other programs: where the head and the windows are (PoseIpc.h)
  void SummonWindows();
  void UpdateHeadFollow(float dt);  // the VR menu stays in the middle of the view
  bool Shown(int i) const {  // drawn and interactive this frame
    const Win& w = windows_[i];
    return w.active && w.visible && w.hasImage && (!allHidden_ || w.interactive) &&
           (w.gazeShown || grabs_[0].window == i || grabs_[1].window == i);
  }
  bool PointOnPlane(const Win& w, const Pose& ray, Vec3& local) const;
  void UpdateInteraction(float dt);
  void StartGrab(int h, const Hover& hit);
  void ReleaseGrab(int h);
  void UpdateContent();
  void UpdateModel(int i);                        // load / unload
  void RenderModels(const XrFrameEndInfo* info);  // every frame, for the current eye positions
  void UpdateAnimations(float dt);
  void UpdatePixelDensity(const XrFrameEndInfo* info);
  int ChooseMipLevel(const Win& w) const;
  bool EnsureMipTexture(Win& w, uint32_t width, uint32_t height);
  void SetStatus(int i, const std::string& status);
  void BuildLayers(const XrFrameEndInfo* info);
  void RenderMirror(const XrFrameEndInfo* info, bool withWindows);

  Pose World(const Win& w) const { return center_ * w.rel; }
  bool Intersect(const Win& w, const Pose& ray, float margin, float& dist, Vec3& local) const;
  // Invisible border around each window that grabs instead of clicking (easier to hit than
  // the window edge, especially with a jittery hand-tracking ray).
  static float GrabMargin(const Win& w);

  bool CreateSwapchain(uint32_t w, uint32_t h, Swapchain& sc);
  void DestroySwapchain(Swapchain& sc);
  bool WriteSwapchain(Swapchain& sc, const std::function<void(ID3D11Texture2D*)>& fn);
  bool CreateStaticSwapchain(uint32_t w, uint32_t h, const std::vector<uint32_t>& bgra, Swapchain& sc);

  const NextDispatch& next_;
  XrInstance instance_;
  XrSystemId system_;
  XrSession session_;
  std::unique_ptr<D3D12Bridge> bridge_;  // only in a D3D12 session; device_ is its D3D11 device then
  ComPtr<ID3D11Device> device_;
  ComPtr<ID3D11Device1> device1_;
  ComPtr<ID3D11DeviceContext> context_;
  InputActions& actions_;
  SessionInput input_;
  bool handTrackingExt_, colorScaleBias_;
  std::string runtimeName_, appName_;
  LUID adapterLuid_{};

  bool disabled_ = false;
  int64_t format_ = 0;
  uint32_t maxLayers_ = 16;
  XrSpace localSpace_ = XR_NULL_HANDLE;
  XrSpace viewSpace_ = XR_NULL_HANDLE;

  ipc::SharedState shm_;
  gaze::Publisher gaze_;
  poses::Publisher poses_;
  uint64_t nextOpenTry_ = 0;
  bool connected_ = false;
  bool wasConnected_ = false;
  uint32_t appInstance_ = 0;
  uint32_t recenterSerial_ = 0;
  bool recenterPending_ = true;
  bool allHidden_ = false, interaction_ = true, showCursor_ = true, haptics_ = true;
  float scaleSpeed_ = 1.0f, pushPullSpeed_ = 0.75f;
  float lookMarginDeg_ = 10.0f;
  float sharpness_ = 1.0f;
  bool headAim_ = false;
  float pointerSmoothing_ = 0.5f;
  RaySteady headSteady_;  // head aim: light smoothing + click steadying
  float pixelsPerRadian_ = 0.0f;  // display density at the view center, from the game's projection layer
  DXGI_FORMAT mipSrvFormat_ = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;

  Win windows_[ipc::kMaxWindows];
  Swapchain cursor_, frameHover_, frameZone_, frameGrab_, frameKeys_, glow_;

  Pose center_;
  Pose head_;
  bool headValid_ = false;
  bool centered_ = false;  // first recenter with a really tracked head pose done
  int trackedFrames_ = 0;
  int validFrames_ = 0;
  Vec3 lastTrackedPos_;
  XrTime lastTime_ = 0;
  double time_ = 0;

  Grab grabs_[2];
  Hover hover_[2];
  int lastHover_[2]{-1, -1};
  bool prevGrab_[2]{}, prevSelect_[2]{};
  // Last time the ray was on a grab zone: a pinch jerks the hand ray, so a pinch that starts
  // just after leaving the zone still counts as grabbing.
  int zoneWindow_[2]{-1, -1};
  double zoneTime_[2]{-1e9, -1e9};
  int mouseCapture_[2]{-1, -1};  // mouse window holding the "mouse button" of this hand
  bool mouseByPinch_[2]{};
  float twoHandStartDist_ = 0, twoHandStartWidth_ = 0;

  std::string lastError_;
  size_t lastLayerCount_ = static_cast<size_t>(-1);

  std::vector<const XrCompositionLayerBaseHeader*> layers_;
  std::vector<XrCompositionLayerQuad> quads_;
  std::vector<XrCompositionLayerColorScaleBiasKHR> colorScales_;

  // spectator mirror
  std::mutex swapchainMutex_;
  std::map<XrSwapchain, GameSwapchain> gameSwapchains_;
  bool forgetMirrorViews_ = false;  // guarded by swapchainMutex_
  // D3D12 session: the eye picture is copied when the game releases it (later it belongs to the
  // runtime). Which image that is, the previous frame tells. All guarded by swapchainMutex_.
  struct EyeCopy {
    XrSwapchain wanted = XR_NULL_HANDLE;  // null: mirror off
    uint32_t wantedIndex = 0;             // array slice
    XrSwapchain swapchain = XR_NULL_HANDLE;  // what `transfer` holds
    uint32_t arrayIndex = 0;
    uint32_t width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    D3D12Bridge::Transfer transfer;
    std::string error;
  } eyeCopy_;
  int eyeCopyMissing_ = 0;  // frames in a row without a matching copy
  std::unique_ptr<ModelRenderer> models_;
  float eyeDistance_ = 0.064f;  // meters, from the game's own views
  std::unique_ptr<Mirror> mirror_;
  std::vector<Mirror::Quad> mirrorQuads_;  // the overlay quads of this frame, for the mirror
  bool mirrorEnabled_ = false;
  uint32_t mirrorWidth_ = 1920, mirrorHeight_ = 1080;
  float mirrorZoom_ = 1.0f;
  uint32_t mirrorFrame_ = 0;
  std::string mirrorLogged_;
};
