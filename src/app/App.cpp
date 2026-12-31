#include "App.h"

#include "Gui.h"
#include "ImageSource.h"
#include "Lang.h"
#include "Log.h"
#include "ModelSource.h"
#include "Util.h"
#include "WindowCaptureSource.h"

#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace std::chrono_literals;

namespace {
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr int kMaxUserWindows = ipc::kMaxWindows - 1;  // one slot is reserved for the VR menu

std::string BindingsKey(const std::vector<BindingConfig>& bs) {
  std::string k;
  for (const auto& b : bs) k += b.action + "|" + b.window + "|" + b.key + "|" + b.joystick + "|" + b.ButtonsText() + ";";
  return k;
}
}  // namespace

App::App(std::atomic<bool>& quit) : quit_(quit) {
  menuCfg_.name = "VR-Menü";
  menuCfg_.type = "menu";
  menuCfg_.visible = false;
  menuCfg_.lookToShow = 0;
  menuCfg_.position = {0.0f, -0.15f, -0.5f};
}

App::~App() {
  settings_.reset();
  mirror_.reset();
  for (auto& s : slots_)
    if (s.handle) CloseHandle(s.handle);
  slots_.clear();
  vrMenu_.reset();
  if (trayCreated_) {
    NOTIFYICONDATAW nid{sizeof(nid)};
    nid.hWnd = hwnd_;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
  }
  if (hwnd_) DestroyWindow(hwnd_);
}

int App::Run(const std::filesystem::path& configPath) {
  if (!cfg_.Load(configPath)) return 1;
  i18n::Apply(cfg_.language);
  loggedLook_ = cfg_.lookToShow;
  if (!Init()) return 1;

  Log("Running. Settings: tray icon (double-click), quit via its menu. Start Elite Dangerous in VR - the windows "
      "appear there.");
  OpenSettings();
  lastTick_ = GetTickCount64();
  keepAlive_ = std::jthread([this](std::stop_token stop) { KeepAlive(stop); });
  while (!quit_) {
    // ~60 Hz, but wake up immediately for window/hotkey messages
    MsgWaitForMultipleObjects(0, nullptr, FALSE, 16, QS_ALLINPUT);
    Tick();
    const uint64_t now = GetTickCount64(), before = lastTick_.exchange(now);
    if (now - before > 1000) Log("Main loop was blocked for {} ms (slow disk or device?)", now - before);
  }

  keepAlive_.request_stop();
  keepAlive_.join();
  if (auto lock = shm_.Acquire(100)) shm_.Get()->appHeartbeat = 0;  // tell the layer we are gone
  SaveIfIdle(true);
  return 0;
}

// The main loop can block for seconds, e.g. when the SSD does not answer while a file is read or
// written. The layer would take the app for closed and hide everything, so the heartbeat has its own
// thread, which must not touch files (no Log here). An app that hangs for good is still given up.
void App::KeepAlive(std::stop_token stop) {
  constexpr uint64_t kGiveUpMs = 60000;
  auto* beat = reinterpret_cast<volatile LONG64*>(&shm_.Get()->appHeartbeat);
  while (!stop.stop_requested()) {
    const uint64_t now = GetTickCount64();
    // no mutex: the main thread may be holding it while it is blocked
    if (now - std::min(now, lastTick_.load()) < kGiveUpMs) InterlockedExchange64(beat, static_cast<LONG64>(now));
    Sleep(100);
  }
}

bool App::Init() {
  if (!d3d_.Init()) return false;
  if (!shm_.Create()) {
    Log("Cannot create shared memory (error {})", GetLastError());
    return false;
  }
  appInstance_ = static_cast<uint32_t>(GetTickCount64() ^ (static_cast<uint64_t>(GetCurrentProcessId()) << 16));

  // Hidden window: tray icon messages + DirectInput cooperative level.
  WNDCLASSW wc{};
  wc.lpfnWndProc = HiddenWndProc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.lpszClassName = L"EDOverlayBoardHidden";
  RegisterClassW(&wc);
  hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"EDOverlayBoard", WS_OVERLAPPED, 0, 0, 1, 1, nullptr, nullptr,
                          wc.hInstance, nullptr);
  SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
  CreateTrayIcon();
  joysticks_.Init(hwnd_);
  RegisterBindings();

  {
    auto lock = shm_.Acquire(1000);
    ipc::State* st = shm_.Get();
    uint32_t oldRecenter = st->magic == ipc::kMagic ? st->recenterSerial : 0;
    std::memset(st, 0, sizeof(ipc::State));
    st->magic = ipc::kMagic;
    st->version = ipc::kVersion;
    st->appInstance = appInstance_;
    st->recenterSerial = recenterSerial_ = oldRecenter;
  }

  vrMenu_ = std::make_unique<VrMenu>(*this);
  RebuildSlots();
  settings_ = std::make_unique<SettingsWindow>(*this);
  mirror_ = std::make_unique<MirrorWindow>(d3d_);
  return true;
}

// ---------------------------------------------------------------------------
// Slots (one per window + the VR menu)

std::unique_ptr<ContentSource> App::MakeSource(const WindowConfig& c) {
  if (c.type == "images") return std::make_unique<ImageSource>(d3d_, c, cfg_.Dir());
  if (c.type == "model") return std::make_unique<ModelSource>(c, cfg_.Dir(), appInstance_, ++nextGeneration_);
  if (c.type != "window")
    Log("Window '{}': unknown type '{}' (use \"window\", \"images\" or \"model\")", c.name, c.type);
  return std::make_unique<WindowCaptureSource>(d3d_, c);
}

void App::RebuildSlots() {
  StopKeyboard("window list changed");
  lastMouseSlot_ = -1;
  for (auto& s : slots_)
    if (s.handle) CloseHandle(s.handle);
  slots_.clear();

  if (static_cast<int>(cfg_.windows.size()) > kMaxUserWindows) {
    Log("Only {} windows are supported, ignoring the rest", kMaxUserWindows);
    cfg_.windows.resize(kMaxUserWindows);
  }
  for (auto& c : cfg_.windows) {
    Slot s;
    s.cfg = &c;
    s.owned = MakeSource(c);
    s.source = s.owned.get();
    s.sourceKey = c.SourceKey();
    slots_.push_back(std::move(s));
  }
  Slot menu;
  menu.cfg = &menuCfg_;
  menu.internal = true;
  menu.source = vrMenu_.get();
  menuCfg_.width = cfg_.menuWidth;
  slots_.push_back(std::move(menu));

  auto lock = shm_.Acquire(1000);
  ipc::State* st = shm_.Get();
  st->windowCount = static_cast<uint32_t>(slots_.size());
  for (int i = 0; i < ipc::kMaxWindows; ++i) {
    auto& w = st->windows[i];
    if (i >= static_cast<int>(slots_.size())) {
      w.active = 0;
      continue;
    }
    auto& s = slots_[static_cast<size_t>(i)];
    // ignore whatever the layer reported for the previous occupant of this slot
    s.seenLayerPlacement = w.layerPlacementSerial;
    s.seenClick = w.clickSerial;
    s.seenDown = w.pointerDownSerial;
    s.seenUp = w.pointerUpSerial;
    s.seenWheel = w.pointerWheel;
    s.seenWheelX = w.pointerWheelX;
    w.active = 1;
    w.texWidth = w.texHeight = w.texGeneration = w.contentVersion = w.modelGeneration = 0;
    s.pushPlacement = true;
  }
}

void App::RegisterBindings() {
  joysticks_.ClearBindings();
  int keys = 0, buttons = 0;
  std::vector<KeyboardCapture::Hotkey> captureKeys;  // hotkeys still work while the keyboard is captured
  for (size_t i = 0; i < cfg_.bindings.size(); ++i) {
    const auto& b = cfg_.bindings[i];
    const int id = static_cast<int>(i);
    if (KeyboardCapture::Hotkey hk{0, 0, id + 1}; !b.key.empty() && HotkeyManager::Parse(b.key, hk.modifiers, hk.vk))
      captureKeys.push_back(hk);
    if (!b.key.empty()) ++keys;
    if (!b.buttons.empty()) {
      joysticks_.AddBinding(id, b.joystick, b.buttons);
      ++buttons;
    }
  }
  keyboard_.SetHotkeys(std::move(captureKeys));
  RegisterHotkeys();
  Log("Bindings: {} key(s), {} joystick button(s)", keys, buttons);
}

void App::RegisterHotkeys() {
  hotkeys_.UnregisterAll();
  if (!hotkeysActive_ || keyLearning_) return;
  for (size_t i = 0; i < cfg_.bindings.size(); ++i)
    if (const auto& key = cfg_.bindings[i].key; !key.empty()) hotkeys_.Register(static_cast<int>(i) + 1, key);
}

// A registered hotkey is taken away from all other programs. A plain key such as Home would be
// unusable at the desktop, so the hotkeys are given back while another program has the focus.
void App::UpdateHotkeyFocus() {
  const DWORD gamePid = vrStatus_.connected ? mirrorSource_.pid : 0;
  // no foreground window for a moment while the focus changes: keep the last state
  if (HWND fg = GetForegroundWindow(); fg && (fg != foreground_ || gamePid != gamePid_)) {
    foreground_ = fg;
    gamePid_ = gamePid;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    gameFocused_ = (gamePid != 0 && pid == gamePid) || ContainsI(ProcessFileName(fg), L"EliteDangerous");
  }
  const bool active = !cfg_.hotkeysOnlyInGame || gameFocused_;
  if (active == hotkeysActive_) return;
  hotkeysActive_ = active;
  RegisterHotkeys();
}

void App::ConfigChanged(bool structural) {
  if (cfg_.lookToShow != loggedLook_) {
    loggedLook_ = cfg_.lookToShow;
    Log("Only show when looking at it: {}", loggedLook_ ? "on" : "off");
  }
  if (structural) {
    RebuildSlots();
  } else {
    for (auto& s : slots_) {
      if (s.internal) continue;
      std::string key = s.cfg->SourceKey();
      if (key != s.sourceKey) {
        s.owned = MakeSource(*s.cfg);
        s.source = s.owned.get();
        s.sourceKey = key;
      }
      s.pending = true;
    }
  }
  static std::string lastBindings;
  std::string bk = BindingsKey(cfg_.bindings);
  if (bk != lastBindings) {
    lastBindings = bk;
    RegisterBindings();
  }
  if (std::fabs(menuCfg_.width - cfg_.menuWidth) > 1e-4f) {
    menuCfg_.width = cfg_.menuWidth;
    slots_.back().pushPlacement = true;
  }
  MarkDirty();
}

void App::PlacementEdited(int window) {
  if (window >= 0 && window < static_cast<int>(slots_.size())) slots_[static_cast<size_t>(window)].pushPlacement = true;
  MarkDirty();
}

// ---------------------------------------------------------------------------
// Main loop

void App::Tick() {
  UpdateHotkeyFocus();
  std::vector<int> fired;
  MSG msg;
  while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
    if (msg.message == WM_HOTKEY) {
      fired.push_back(static_cast<int>(msg.wParam) - 1);
      continue;
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  for (const auto& e : keyboard_.Drain()) {  // keyboard mode: keys taken away from the game
    if (e.binding > 0)
      fired.push_back(e.binding - 1);
    else
      ForwardKey(e);
  }
  for (int id : joysticks_.Poll()) fired.push_back(id);
  UpdateLearning();
  if (!Learning()) {
    std::sort(fired.begin(), fired.end());
    fired.erase(std::unique(fired.begin(), fired.end()), fired.end());  // same button on two identical devices
    for (int id : fired)
      if (id >= 0 && id < static_cast<int>(cfg_.bindings.size())) Execute(cfg_.bindings[static_cast<size_t>(id)]);
  }

  UpdateShipLayout();

  for (auto& s : slots_) {
    bool changed = false;
    ID3D11Texture2D* tex = s.source ? s.source->Update(changed) : nullptr;
    s.pending |= changed;
    bool shown = WindowOn(s);
    if (tex && s.pending && shown) s.pending = !Publish(s, tex);
  }

  if (settings_) settings_->Frame();
  CheckKeyboard();
  SyncShared();
  FollowGameGpu();
  if (mirror_->TakeClosed()) {  // closing the mirror window switches the mirror off
    cfg_.mirror = false;
    MarkDirty();
  }
  mirror_->Update(cfg_.mirror, mirrorSource_);
  UpdateShowSounds();
  SaveIfIdle(false);
}

// Sound when a window appears / disappears in VR, matching its show effect. The layer decides
// what is drawn (it also knows about looking at / away), so its gaze info is the source.
// Only changes caused by the user (hotkey, menu, settings, ship layout) are heard, plus - if
// switched on - appearing / disappearing by looking at a window.
bool App::WindowOn(const Slot& s) const {
  if (s.internal) return s.cfg->visible;
  return s.cfg->visible && !allHidden_ && !HeldBack();
}

void App::UpdateShowSounds() {
  sounds_.Update();
  const uint64_t now = GetTickCount64();
  for (auto& s : slots_) {
    const int want = WindowOn(s) ? 1 : 0;
    if (s.want >= 0 && want != s.want) s.wantChangedAt = now;
    s.want = want;
  }

  static gaze::State g;  // ~1.3 KB, not on the stack every tick
  if (!gaze_.Read(g)) {
    for (auto& s : slots_) s.seenShown = -1;  // game not running: start fresh next time
    return;
  }
  const size_t n = std::min(slots_.size(), static_cast<size_t>(gaze::kMaxWindows));
  for (size_t i = 0; i < n; ++i) {
    Slot& s = slots_[i];
    const gaze::Entry& e = g.windows[i];
    if (!e.active || s.cfg->name.compare(0, sizeof(e.name) - 1, e.name) != 0) {  // layer not updated yet
      s.seenShown = -1;
      continue;
    }
    const int shown = e.shown ? 1 : 0;
    const int before = s.seenShown;
    s.seenShown = shown;
    if (before < 0 || before == shown || s.internal) continue;

    const bool byUser = now - s.wantChangedAt < 1500;  // the layer follows within a few frames
    const bool look = s.cfg->OnlyWhenLooking(cfg_.lookToShow);
    if (byUser || (look && cfg_.showSoundOnLook)) sounds_.PlayEffect(s.cfg->showEffect, shown != 0, cfg_.showSoundVolume);
  }
}

bool App::Publish(Slot& s, ID3D11Texture2D* src) {
  D3D11_TEXTURE2D_DESC sd{};
  src->GetDesc(&sd);

  if (!s.shared || s.width != sd.Width || s.height != sd.Height) {
    if (s.handle) CloseHandle(s.handle);
    s.handle = nullptr;
    s.shared = nullptr;
    s.mutex = nullptr;

    D3D11_TEXTURE2D_DESC d{};
    d.Width = sd.Width;
    d.Height = sd.Height;
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    d.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
    winrt::com_ptr<ID3D11Texture2D> tex;
    if (FAILED(d3d_.Device()->CreateTexture2D(&d, nullptr, tex.put()))) {
      Log("Window '{}': cannot create shared texture {}x{}", s.cfg->name, sd.Width, sd.Height);
      return false;
    }
    const uint32_t gen = ++nextGeneration_;
    auto name = ipc::TextureName(appInstance_, gen);
    HRESULT hr = tex.as<IDXGIResource1>()->CreateSharedHandle(
        nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, name.c_str(), &s.handle);
    if (FAILED(hr)) {
      Log("Window '{}': CreateSharedHandle failed: 0x{:08X}", s.cfg->name, static_cast<uint32_t>(hr));
      return false;
    }
    s.shared = tex;
    s.mutex = tex.as<IDXGIKeyedMutex>();
    s.width = sd.Width;
    s.height = sd.Height;
    s.generation = gen;
  }

  if (s.mutex->AcquireSync(0, 5) != S_OK) return false;  // the layer is copying right now; retry next tick
  // filter color (dims bright pictures) and opacity (baked into the alpha, so it works
  // without XR_KHR_composition_layer_color_scale_bias, e.g. with VDXR); never for the VR menu
  float tint[3];
  s.cfg->TintFactor(tint);
  const float alpha = s.cfg->EffectiveOpacity();
  s.publishedAlpha = alpha;
  if (s.internal || (!s.cfg->Tinted() && alpha >= 0.999f) ||
      !d3d_.CopyTinted(s.shared.get(), src, tint, alpha, s.cfg->type != "images")) {
    d3d_.Context()->CopyResource(s.shared.get(), src);
    s.publishedAlpha = 1.0f;
  }
  s.mutex->ReleaseSync(0);
  d3d_.Context()->Flush();
  ++s.version;
  return true;
}

void App::SyncShared() {
  auto lock = shm_.Acquire(5);
  if (!lock) return;
  ipc::State* st = shm_.Get();
  const uint64_t now = GetTickCount64();

  st->appHeartbeat = now;
  st->recenterSerial = recenterSerial_;
  st->allHidden = allHidden_;
  st->interactionEnabled = interactionEnabled_;
  st->showCursor = cfg_.showCursor;
  st->haptics = cfg_.haptics;
  st->scaleSpeed = cfg_.scaleSpeed;
  st->pushPullSpeed = cfg_.pushPullSpeed;
  st->lookMarginDeg = std::clamp(cfg_.lookMarginDeg, 0.0f, 90.0f);
  st->sharpness = std::clamp(cfg_.sharpness, 0.5f, 4.0f);
  st->pointerSmoothing = std::clamp(cfg_.pointerSmoothing, 0.0f, 1.0f);
  st->headAim = cfg_.headAim;
  st->mirrorEnabled = cfg_.mirror;
  st->mirrorWidth = static_cast<uint32_t>(std::clamp(cfg_.mirrorWidth, 320, 3840));
  st->mirrorHeight = static_cast<uint32_t>(std::clamp(cfg_.mirrorHeight, 180, 2160));
  st->mirrorZoom = std::clamp(cfg_.mirrorZoom, 1.0f, 3.0f);
  st->windowCount = static_cast<uint32_t>(slots_.size());

  for (size_t i = 0; i < slots_.size(); ++i) {
    auto& s = slots_[i];
    auto& w = st->windows[i];
    const WindowConfig& c = *s.cfg;
    strncpy_s(w.name, c.name.c_str(), _TRUNCATE);
    w.active = 1;
    w.visible = s.internal ? c.visible : c.visible && !HeldBack();
    w.locked = c.locked;
    // opacity is in the texture alpha: the layer blends with it (and must not fade a second time)
    w.opaque = c.type != "images" && (s.internal || s.publishedAlpha >= 0.999f);
    w.lookToShow = !s.internal && c.OnlyWhenLooking(cfg_.lookToShow);
    w.interactive = s.internal;
    // VR menu and clickable program windows: trigger/pinch act as a mouse (click, drag, wheel)
    const bool mouse = s.internal || (c.type == "window" && c.forwardClicks);
    w.mouseInput = mouse;
    // a program window that is not clickable can only be moved: the dot would just be in the way
    // (kneeboard pages keep it, unless they are not clickable: where you click turns the page)
    w.pointerDot = mouse || c.type == "model" || (c.type == "images" && c.forwardClicks);
    w.keyboardFocus = static_cast<int>(i) == keyboardSlot_;
    if (s.source && !s.internal) {
      s.source->SetSwipe(c.dragScroll, std::clamp(cfg_.swipeSpeed, 0.05f, 10.0f));
      s.source->SetFrame(c.frame);
    }
    if (s.mouse && !mouse && s.source) {  // switched off while in use: release the button
      s.source->SetPointer(false, 0.0f, 0.0f);
      s.source->AddButton(false);
    }
    s.mouse = mouse;
    w.summonOnShow = s.internal;
    w.headerFraction = 0.0f;  // the VR menu follows the head: no grab zone
    w.opacity = 1.0f;
    w.showEffect = s.internal ? 0u : static_cast<uint32_t>(std::clamp(c.showEffect, 0, int(ipc::kEffectCount) - 1));
    w.texWidth = s.width;
    w.texHeight = s.height;
    w.texGeneration = s.generation;
    w.contentVersion = s.version;
    w.modelGeneration = s.source ? s.source->ModelGeneration() : 0;
    c.TintFactor(w.modelTint);
    w.modelTint[3] = c.EffectiveOpacity();

    if (s.pushPlacement) {  // config / settings window -> layer
      w.appPlacement = ipc::Placement::From(Pose::FromEulerDeg(c.position, c.rotation), c.width);
      w.appPlacementSerial = ++placementSerial_;
      s.pushPlacement = false;
    }
    if (w.layerPlacementSerial != s.seenLayerPlacement) {  // moved/resized in VR
      s.seenLayerPlacement = w.layerPlacementSerial;
      // also the start placement for the next game session
      w.appPlacement = w.layerPlacement;
      Pose p = w.layerPlacement.ToPose();
      s.cfg->position = p.t;
      s.cfg->rotation = p.EulerDeg();
      s.cfg->width = w.layerPlacement.width;
      if (s.internal) cfg_.menuWidth = s.cfg->width;
      MarkDirty();
    }
    if (w.clickSerial != s.seenClick) {
      s.seenClick = w.clickSerial;
      if (!s.internal && !mouse && c.type != "model" && c.forwardClicks) {
        PlayClick();
        s.source->OnClick(w.clickX, w.clickY);
        MarkDirty();
      }
    }
    if (mouse && s.source) {  // pointer events
      s.source->SetPointer(w.pointerActive != 0, w.pointerX, w.pointerY);
      uint32_t downs = std::min(w.pointerDownSerial - s.seenDown, 8u);
      uint32_t ups = std::min(w.pointerUpSerial - s.seenUp, 8u);
      s.seenDown = w.pointerDownSerial;
      s.seenUp = w.pointerUpSerial;
      if (downs > 0) PlayClick();
      if (downs > 0 && !s.internal) {  // the keyboard follows the program window clicked last
        lastMouseSlot_ = static_cast<int>(i);
        if (keyboardSlot_ >= 0 && keyboardSlot_ != lastMouseSlot_) {
          StopKeyboard("other window clicked");
          StartKeyboard();
        }
      }
      for (uint32_t k = 0; k < std::max(downs, ups); ++k) {
        if (k < downs) s.source->AddButton(true);
        if (k < ups) s.source->AddButton(false);
      }
      float wheel = w.pointerWheel - s.seenWheel;
      s.seenWheel = w.pointerWheel;
      if (std::fabs(wheel) > 1e-3f) s.source->AddWheel(wheel);
      float wheelX = w.pointerWheelX - s.seenWheelX;
      s.seenWheelX = w.pointerWheelX;
      if (std::fabs(wheelX) > 1e-3f) s.source->AddWheelX(wheelX);
    }
  }
  for (size_t i = slots_.size(); i < ipc::kMaxWindows; ++i) st->windows[i].active = 0;

  bool connected = st->layerHeartbeat != 0 && now - st->layerHeartbeat < ipc::kHeartbeatTimeoutMs;
  if (connected != vrStatus_.connected) {
    if (connected)
      Log("VR connected: \"{}\" on runtime \"{}\"", st->layerApplication, st->layerRuntime);
    else
      Log("VR disconnected.");
    if (!connected) StopKeyboard("VR disconnected");
  }
  vrStatus_.connected = connected;
  gameGpu_ = connected ? st->layerAdapter : LUID{};
  mirrorSource_.connected = connected;
  mirrorSource_.pid = st->layerPid;
  mirrorSource_.generation = st->mirrorGeneration;
  mirrorSource_.width = st->mirrorTexWidth;
  mirrorSource_.height = st->mirrorTexHeight;
  mirrorSource_.frame = st->mirrorFrame;
  mirrorStatus_ = connected ? std::string(st->mirrorStatus, strnlen(st->mirrorStatus, sizeof(st->mirrorStatus))) : "";
  vrStatus_.application = st->layerApplication;
  vrStatus_.runtime = st->layerRuntime;
  vrStatus_.controllers = st->layerControllers != 0;
  vrStatus_.handTracking = st->layerHandTracking != 0;
}

// PCs with two graphics cards: Windows may give the app another one than the game (laptops, integrated
// graphics). The game cannot open our textures then, so everything moves to its card.
void App::FollowGameGpu() {
  auto same = [](const LUID& a, const LUID& b) { return a.LowPart == b.LowPart && a.HighPart == b.HighPart; };
  if (same(gameGpu_, LUID{})) {
    failedGpu_ = {};
    return;
  }
  if (same(gameGpu_, d3d_.Gpu()) || same(gameGpu_, failedGpu_)) return;

  Log("The game runs on another graphics card - switching to it");
  mirror_->ReleaseDevice();
  if (!d3d_.SwitchTo(gameGpu_)) {
    Log("Cannot switch - windows will not be visible in VR. Assign both programs the same graphics card in the "
        "Windows graphics settings.");
    failedGpu_ = gameGpu_;
    return;
  }
  StopKeyboard("graphics card changed");
  vrMenu_ = std::make_unique<VrMenu>(*this);
  for (auto& s : slots_) {
    if (s.internal) {
      s.source = vrMenu_.get();
    } else if (s.cfg->type != "model") {  // models are not GPU resources of the app
      s.cfg->page = s.source->Page();
      s.owned = MakeSource(*s.cfg);
      s.source = s.owned.get();
    }
    if (s.handle) CloseHandle(s.handle);
    s.handle = nullptr;
    s.shared = nullptr;
    s.mutex = nullptr;
    s.width = s.height = s.generation = 0;  // the layer waits for the next Publish
    s.pending = true;
  }
}

// ---------------------------------------------------------------------------
// Actions

void App::Do(const std::string& action, const std::string& window) {
  BindingConfig b;
  b.action = action;
  b.window = window;
  Execute(b);
}

void App::Execute(const BindingConfig& b) {
  auto forTargets = [&](auto&& fn) {
    for (auto& s : slots_)
      if (!s.internal && (b.window.empty() || s.cfg->name == b.window)) fn(s);
  };

  if (b.action == "recenter") {
    ++recenterSerial_;
    Log("Recenter.");
  } else if (b.action == "toggleAll") {
    allHidden_ = !allHidden_;
    for (auto& s : slots_) s.pending = true;
    Log("{}", allHidden_ ? "All windows hidden." : "All windows shown.");
  } else if (b.action == "toggleWindow") {
    forTargets([&](Slot& s) {
      s.cfg->visible = !s.cfg->visible;
      s.pending = true;
      Log("Window '{}' {}", s.cfg->name, s.cfg->visible ? "shown" : "hidden");
    });
    MarkDirty();
  } else if (b.action == "nextPage") {
    forTargets([](Slot& s) { s.source->NextPage(); });
    MarkDirty();
  } else if (b.action == "prevPage") {
    forTargets([](Slot& s) { s.source->PrevPage(); });
    MarkDirty();
  } else if (b.action == "toggleTransparency") {
    // several targets: all off if any is on, otherwise all on
    bool anyOn = false;
    forTargets([&](Slot& s) { anyOn |= s.cfg->EffectiveOpacity() < 0.999f; });
    forTargets([&](Slot& s) {
      s.cfg->transparent = !anyOn;
      s.pending = true;
    });
    Log("Transparency {}{}", anyOn ? "off" : "on", b.window.empty() ? "" : " for '" + b.window + "'");
    MarkDirty();
  } else if (b.action == "toggleFrame") {
    bool anyOn = false;
    forTargets([&](Slot& s) { anyOn |= s.cfg->type == "images" && s.cfg->frame; });
    forTargets([&](Slot& s) {
      if (s.cfg->type == "images") s.cfg->frame = !anyOn;
    });
    Log("Kneeboard frame {}", anyOn ? "off" : "on");
    MarkDirty();
  } else if (b.action == "toggleInteraction") {
    interactionEnabled_ = !interactionEnabled_;
    Log("{}", interactionEnabled_ ? "Interaction enabled." : "Interaction disabled (windows locked).");
  } else if (b.action == "toggleMenu") {
    menuCfg_.visible = !menuCfg_.visible;
    slots_.back().pending = true;
  } else if (b.action == "toggleKeyboard") {
    if (keyboardSlot_ >= 0)
      StopKeyboard("switched off");
    else
      StartKeyboard();
    PlayClick();
  } else if (b.action == "openSettings") {
    OpenSettings();
  } else {
    Log("Unknown action '{}'", b.action);
  }
}

bool App::MenuVisible() const { return menuCfg_.visible; }

bool App::AnyTransparent() const {
  for (const auto& s : slots_)
    if (!s.internal && s.cfg->EffectiveOpacity() < 0.999f) return true;
  return false;
}

std::string App::MirrorStatus() const { return mirrorStatus_; }

// ---------------------------------------------------------------------------
// PC keyboard into a VR window. Elite keeps the focus; the keys are taken away from it by a
// low-level hook and posted to the program as WM_KEYDOWN / WM_CHAR / WM_KEYUP.

std::string App::KeyboardWindow() const {
  return keyboardSlot_ >= 0 && keyboardSlot_ < static_cast<int>(slots_.size())
             ? slots_[static_cast<size_t>(keyboardSlot_)].cfg->name
             : std::string{};
}

void App::StartKeyboard() {
  // target: the program window clicked last in VR, else the first visible clickable one
  auto usable = [&](int i) {
    if (i < 0 || i >= static_cast<int>(slots_.size())) return false;
    const Slot& s = slots_[static_cast<size_t>(i)];
    return !s.internal && s.mouse && WindowOn(s) && s.source && s.source->KeyboardTarget();
  };
  if (!vrStatus_.connected) {  // at the desktop you can type into the program directly
    Log("Keyboard: only available while the game runs in VR");
    return;
  }
  int slot = usable(lastMouseSlot_) ? lastMouseSlot_ : -1;
  for (int i = 0; slot < 0 && i < static_cast<int>(slots_.size()); ++i)
    if (usable(i)) slot = i;
  if (slot < 0) {
    Log("Keyboard: no visible program window with mouse input to type into");
    return;
  }
  HWND target = slots_[static_cast<size_t>(slot)].source->KeyboardTarget();
  DWORD pid = 0;
  GetWindowThreadProcessId(target, &pid);
  if (!keyboard_.Start(pid)) return;
  keyboardSlot_ = slot;
  keyTarget_ = target;
  std::memset(keyState_, 0, sizeof(keyState_));
  for (int vk : {VK_CAPITAL, VK_NUMLOCK, VK_SCROLL}) keyState_[vk] = GetKeyState(vk) & 1;
  Log("Keyboard: typing into '{}' (window 0x{:X})", slots_[static_cast<size_t>(slot)].cfg->name,
      reinterpret_cast<uintptr_t>(target));
}

void App::StopKeyboard(const char* reason) {
  if (keyboardSlot_ < 0) return;
  keyboard_.Stop();
  if (IsWindow(keyTarget_))  // release whatever is still held, so no modifier gets stuck in the program
    for (int vk = 1; vk < 256; ++vk)
      if ((keyState_[vk] & 0x80) && vk != VK_SHIFT && vk != VK_CONTROL && vk != VK_MENU)
        ForwardKey({static_cast<UINT>(vk), MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC), false, false, 0});
  Log("Keyboard: back to the game ({})", reason);
  keyboardSlot_ = -1;
  keyTarget_ = nullptr;
}

void App::CheckKeyboard() {
  if (keyboardSlot_ < 0) return;
  // Only while the game runs in VR: when it is closed (or the headset sleeps) its layer stops
  // sending heartbeats, and the keyboard goes back to normal by itself.
  if (!vrStatus_.connected) {
    StopKeyboard("game / VR no longer running");
    return;
  }
  const Slot& s = slots_[static_cast<size_t>(keyboardSlot_)];
  HWND target = WindowOn(s) && s.mouse && s.source ? s.source->KeyboardTarget() : nullptr;
  if (!target) {
    StopKeyboard("window hidden or closed");
    return;
  }
  keyTarget_ = target;  // follows the focus inside the program (e.g. a text field clicked in VR)
  DWORD pid = 0;
  GetWindowThreadProcessId(target, &pid);
  keyboard_.SetPassProcess(pid);
}

void App::ForwardKey(const KeyboardCapture::Event& e) {
  if (!IsWindow(keyTarget_) || e.vk == 0 || e.vk > 255) return;
  const bool wasDown = (keyState_[e.vk] & 0x80) != 0;
  if (!e.down && !wasDown) return;  // release of a key we never forwarded (e.g. a hotkey)
  if (e.down) {
    if (!wasDown && (e.vk == VK_CAPITAL || e.vk == VK_NUMLOCK || e.vk == VK_SCROLL)) keyState_[e.vk] ^= 1;
    keyState_[e.vk] |= 0x80;
  } else {
    keyState_[e.vk] &= 0x7F;
  }
  auto both = [&](int generic, int l, int r) { keyState_[generic] = (keyState_[l] | keyState_[r]) & 0x80; };
  both(VK_SHIFT, VK_LSHIFT, VK_RSHIFT);
  both(VK_CONTROL, VK_LCONTROL, VK_RCONTROL);
  both(VK_MENU, VK_LMENU, VK_RMENU);

  const bool alt = (keyState_[VK_MENU] & 0x80) != 0, ctrl = (keyState_[VK_CONTROL] & 0x80) != 0;
  const bool sys = alt && !ctrl;  // Alt+key = system key; Ctrl+Alt is AltGr
  // programs expect the generic VK in WM_KEYDOWN (VK_SHIFT, not VK_LSHIFT)
  UINT vk = e.vk;
  if (vk == VK_LSHIFT || vk == VK_RSHIFT) vk = VK_SHIFT;
  if (vk == VK_LCONTROL || vk == VK_RCONTROL) vk = VK_CONTROL;
  if (vk == VK_LMENU || vk == VK_RMENU) vk = VK_MENU;
  LPARAM lp = 1 | (static_cast<LPARAM>(e.scan & 0xFF) << 16) | (e.extended ? (1 << 24) : 0) | (alt ? (1 << 29) : 0);
  if (e.down && wasDown) lp |= 1 << 30;  // auto repeat
  if (!e.down) lp |= (static_cast<LPARAM>(1) << 30) | (static_cast<LPARAM>(1) << 31);  // was down, going up
  const bool sysUp = !e.down && (sys || vk == VK_MENU);
  const UINT msg = e.down ? (sys ? WM_SYSKEYDOWN : WM_KEYDOWN) : (sysUp ? WM_SYSKEYUP : WM_KEYUP);
  PostMessageW(keyTarget_, msg, vk, lp);

  if (e.down) {  // what TranslateMessage would do: characters with the program's keyboard layout
    wchar_t chars[8]{};
    HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(keyTarget_, nullptr));
    const int n = ToUnicodeEx(e.vk, e.scan, keyState_, chars, 8, 0, layout);
    for (int k = 0; k < n; ++k) PostMessageW(keyTarget_, sys ? WM_SYSCHAR : WM_CHAR, chars[k], lp);
  }
}

std::string App::WindowStatus(int window) const {
  if (window < 0 || window >= static_cast<int>(slots_.size()) || !slots_[static_cast<size_t>(window)].source) return {};
  const auto& s = slots_[static_cast<size_t>(window)];
  std::string st = s.source->Status();
  if (!s.cfg->visible) st += T(" (ausgeblendet)", " (hidden)");
  return st;
}

void App::OpenSettings() {
  if (settings_) settings_->Show();
}

// ---------------------------------------------------------------------------
// "Learn" a key combination / joystick button for the settings window

void App::StartKeyLearning() {
  StopLearning();
  keyLearning_ = true;
  learnedReady_ = learnedCancelled_ = false;
  hotkeys_.UnregisterAll();  // otherwise our own hotkeys would swallow the combination
  for (int vk = 1; vk < 256; ++vk) keysDownAtStart_[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
}

void App::StartJoystickLearning() {
  StopLearning();
  joyLearning_ = true;
  learnedReady_ = learnedCancelled_ = false;
  joysticks_.StartLearning();
  for (int vk = 1; vk < 256; ++vk) keysDownAtStart_[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
}

void App::StopLearning() {
  bool wasKey = keyLearning_;
  keyLearning_ = joyLearning_ = false;
  joysticks_.StopLearning();
  if (wasKey) RegisterBindings();
}

bool App::TakeLearned(std::string& key, JoystickManager::Press& joy, bool& cancelled) {
  if (!learnedReady_) return false;
  key = learnedKey_;
  joy = learnedJoy_;
  cancelled = learnedCancelled_;
  learnedReady_ = learnedCancelled_ = false;
  return true;
}

void App::UpdateLearning() {
  if (!keyLearning_ && !joyLearning_) return;
  auto finish = [&](bool cancelled) {
    learnedCancelled_ = cancelled;
    learnedReady_ = true;
    StopLearning();
  };

  for (int vk = 1; vk < 256; ++vk) {
    bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    if (!down) {
      keysDownAtStart_[vk] = false;
      continue;
    }
    if (keysDownAtStart_[vk]) continue;  // was already held when learning started
    if (vk == VK_ESCAPE) {
      finish(true);
      return;
    }
    if (!keyLearning_) continue;
    switch (vk) {
      case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_LSHIFT: case VK_RSHIFT: case VK_LCONTROL:
      case VK_RCONTROL: case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN:
        continue;
    }
    UINT mods = 0;
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000) mods |= MOD_CONTROL;
    if (GetAsyncKeyState(VK_MENU) & 0x8000) mods |= MOD_ALT;
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) mods |= MOD_SHIFT;
    if ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) mods |= MOD_WIN;
    std::string spec = HotkeyManager::Format(mods, static_cast<UINT>(vk));
    if (spec.empty()) continue;  // unsupported key (mouse buttons, media keys, ...)
    learnedKey_ = spec;
    finish(false);
    return;
  }

  if (joyLearning_ && joysticks_.TakeLearned(learnedJoy_)) finish(false);
}

// ---------------------------------------------------------------------------
// Tray icon

void App::CreateTrayIcon() {
  NOTIFYICONDATAW nid{sizeof(nid)};
  nid.hWnd = hwnd_;
  nid.uID = 1;
  nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  nid.uCallbackMessage = kTrayMessage;
  nid.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
  if (!nid.hIcon) nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
  wcscpy_s(nid.szTip, T(L"ED Overlay Board (Doppelklick = Einstellungen)", L"ED Overlay Board (double-click = settings)"));
  trayCreated_ = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
}

void App::SetLanguage(const std::string& language) {
  cfg_.language = language;
  i18n::Apply(language);
  if (trayCreated_) {  // tray tooltip
    NOTIFYICONDATAW nid{sizeof(nid)};
    nid.hWnd = hwnd_;
    nid.uID = 1;
    nid.uFlags = NIF_TIP;
    wcscpy_s(nid.szTip, T(L"ED Overlay Board (Doppelklick = Einstellungen)", L"ED Overlay Board (double-click = settings)"));
    Shell_NotifyIconW(NIM_MODIFY, &nid);
  }
  ConfigChanged(false);
}

void App::ShowTrayMenu() {
  HMENU menu = CreatePopupMenu();
  AppendMenuW(menu, MF_STRING, 1, T(L"Einstellungen", L"Settings"));
  AppendMenuW(menu, MF_STRING, 2,
              MenuVisible() ? T(L"VR-Menü ausblenden", L"Hide VR menu") : T(L"VR-Menü einblenden", L"Show VR menu"));
  AppendMenuW(menu, MF_STRING, 3, T(L"Zentrieren", L"Recenter"));
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, 9, T(L"Beenden", L"Quit"));
  POINT pt;
  GetCursorPos(&pt);
  SetForegroundWindow(hwnd_);
  int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd_, nullptr);
  DestroyMenu(menu);
  switch (cmd) {
    case 1: OpenSettings(); break;
    case 2: Do("toggleMenu"); break;
    case 3: Do("recenter"); break;
    case 9: Quit(); break;
  }
}

LRESULT CALLBACK App::HiddenWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  auto* self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (self && msg == kTrayMessage) {
    switch (LOWORD(lp)) {
      case WM_LBUTTONDBLCLK: self->OpenSettings(); break;
      case WM_RBUTTONUP:
      case WM_CONTEXTMENU: self->ShowTrayMenu(); break;
    }
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Per-ship layouts: every ship type (and SRV / fighter / on foot / taxi) remembers where the
// windows are and which ones are shown. A ship seen for the first time starts with the layout
// of the previous one.

void App::UpdateShipLayout() {
  const std::string& ship = ships_.Poll();
  if (!cfg_.perShipLayouts) {
    if (!activeLayout_.empty()) {
      StoreLayout();
      activeLayout_.clear();
      Log("Per-ship layouts off");
    }
    return;
  }
  if (ship.empty() || ship == activeLayout_) return;

  auto hiddenList = [&] {  // for the log: which windows are hidden right now
    std::string h;
    for (const auto& c : cfg_.windows)
      if (!c.visible) h += (h.empty() ? "" : ", ") + c.name;
    return h.empty() ? std::string("none") : h;
  };
  StoreLayout();  // keep the latest changes of the ship we leave
  if (!activeLayout_.empty()) Log("Layout '{}' stored (hidden: {})", activeLayout_, hiddenList());
  if (ShipTracker::IsShip(activeLayout_)) lastShip_ = activeLayout_;
  activeLayout_ = ship;
  auto it = cfg_.shipLayouts.find(ship);
  const bool known = it != cfg_.shipLayouts.end();
  // a ship seen for the first time starts like the last ship flown (not like the SRV / on foot)
  if (!known && ShipTracker::IsShip(ship) && !lastShip_.empty()) it = cfg_.shipLayouts.find(lastShip_);
  if (it == cfg_.shipLayouts.end()) {
    Log("Layout '{}': new, starting with the current window positions", ship);
  } else {
    int applied = 0;
    for (auto& s : slots_) {
      if (s.internal) continue;
      auto p = it->second.find(s.cfg->name);
      if (p == it->second.end()) continue;  // window added later: stays where it is
      s.cfg->position = p->second.position;
      s.cfg->rotation = p->second.rotation;
      s.cfg->width = p->second.width;
      s.cfg->visible = p->second.visible;
      s.pushPlacement = true;
      s.pending = true;
      ++applied;
    }
    if (known)
      Log("Layout '{}' applied ({} window(s), hidden: {})", ship, applied, hiddenList());
    else
      Log("Layout '{}': new, starting with the layout of '{}' (hidden: {})", ship, lastShip_, hiddenList());
  }
  StoreLayout();
  MarkDirty();
}

void App::StoreLayout() {
  if (activeLayout_.empty()) return;
  auto& layout = cfg_.shipLayouts[activeLayout_];
  for (const auto& c : cfg_.windows) layout[c.name] = {c.position, c.rotation, c.width, c.visible};
}

void App::DeleteLayout(const std::string& ship) {
  if (ship == activeLayout_) return;  // the active one is rewritten right away anyway
  if (cfg_.shipLayouts.erase(ship)) {
    Log("Layout '{}' deleted", ship);
    MarkDirty();
  }
}

// ---------------------------------------------------------------------------

void App::MarkDirty() {
  dirty_ = true;
  dirtySince_ = std::chrono::steady_clock::now();
}

void App::SaveIfIdle(bool force) {
  if (!dirty_) return;
  if (!force && std::chrono::steady_clock::now() - dirtySince_ < 1500ms) return;
  for (auto& s : slots_)
    if (!s.internal) s.cfg->page = s.source->Page();
  StoreLayout();
  if (cfg_.Save()) Log("Settings saved.");
  dirty_ = false;
}
