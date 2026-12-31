#pragma once

#include "Sounds.h"
#include "Config.h"
#include "ContentSource.h"
#include "D3D.h"
#include "GazeIpc.h"
#include "HotkeyManager.h"
#include "Ipc.h"
#include "JoystickManager.h"
#include "KeyboardCapture.h"
#include "MirrorWindow.h"
#include "ShipTracker.h"

#include <dxgi1_2.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

class SettingsWindow;
class VrMenu;

// Companion app: produces the window contents, handles hotkeys/joysticks, the config,
// the desktop settings window and the VR quick menu. The OpenXR layer inside the game
// picks everything up through shared memory.
class App {
 public:
  explicit App(std::atomic<bool>& quit);
  ~App();
  int Run(const std::filesystem::path& configPath);

  // ---- API for the settings window and the VR menu --------------------------------
  AppConfig& Config() { return cfg_; }
  D3D& Graphics() { return d3d_; }
  void ConfigChanged(bool structural);  // apply immediately, save shortly after
  void PlacementEdited(int window);     // position/rotation/width typed in the settings
  void Do(const std::string& action, const std::string& window = {});
  std::string WindowStatus(int window) const;
  void SetLanguage(const std::string& language);  // "de" / "en"; applies and saves
  void PlayClick() { sounds_.Play(Sounds::kClick, cfg_.clickVolume); }
  void PlayShowSound(int effect) { sounds_.PlayEffect(effect, true, cfg_.showSoundVolume); }  // preview

  struct VrStatus {
    bool connected = false;
    std::string application, runtime;
    bool controllers = false, handTracking = false;
  };
  const VrStatus& Status() const { return vrStatus_; }
  bool InteractionEnabled() const { return interactionEnabled_; }
  bool AllHidden() const { return allHidden_; }
  bool AnyTransparent() const;  // some window has transparency switched on (and opacity < 1)
  bool MenuVisible() const;
  // PC keyboard into a VR window: name of the window receiving the keys, "" = off
  std::string KeyboardWindow() const;

  void StartKeyLearning();
  void StartJoystickLearning();
  void StopLearning();
  bool Learning() const { return keyLearning_ || joyLearning_; }
  // returns true once when something was learned (key: spec, joystick: device+button) or cancelled
  bool TakeLearned(std::string& key, JoystickManager::Press& joy, bool& cancelled);
  std::vector<std::string> JoystickNames() const { return joysticks_.DeviceNames(); }

  // per-ship layouts: ship type / vehicle detected from the game journal ("" = unknown) and
  // the layout currently in use ("" = per-ship layouts off or nothing detected yet)
  const std::string& CurrentShip() const { return ships_.Current(); }
  bool InGame() const { return ships_.InGame(); }
  bool HeldBack() const { return cfg_.onlyInGame && ships_.Available() && !ships_.InGame(); }
  const std::string& ActiveLayout() const { return activeLayout_; }
  void DeleteLayout(const std::string& ship);

  // spectator mirror for OBS: what the layer reports ("" = game not running)
  std::string MirrorStatus() const;

  void OpenSettings();
  void Quit() { quit_ = true; }

 private:
  struct Slot {
    WindowConfig* cfg = nullptr;
    bool internal = false;  // the VR menu
    std::unique_ptr<ContentSource> owned;
    ContentSource* source = nullptr;
    std::string sourceKey;
    winrt::com_ptr<ID3D11Texture2D> shared;
    winrt::com_ptr<IDXGIKeyedMutex> mutex;
    HANDLE handle = nullptr;
    uint32_t width = 0, height = 0;
    uint32_t generation = 0;
    uint32_t version = 0;
    bool pending = true;
    bool pushPlacement = true;
    uint32_t seenLayerPlacement = 0, seenClick = 0, seenDown = 0, seenUp = 0;
    float seenWheel = 0.0f, seenWheelX = 0.0f;
    bool mouse = false;  // mouse input enabled (last value sent to the layer)
    int want = -1;       // visible by config / "hide all" (-1 = not known yet)
    uint64_t wantChangedAt = 0;  // GetTickCount64() of the last change of `want`
    int seenShown = -1;  // drawn in VR according to the layer (-1 = not known)
    float publishedAlpha = 1.0f;  // opacity baked into the shared texture
  };

  bool Init();
  void Tick();
  void Execute(const BindingConfig& b);
  void RegisterBindings();
  void RegisterHotkeys();
  void UpdateHotkeyFocus();  // hotkeys only while the game has the focus
  void RebuildSlots();
  std::unique_ptr<ContentSource> MakeSource(const WindowConfig& c);
  bool Publish(Slot& s, ID3D11Texture2D* src);
  void SyncShared();
  void FollowGameGpu();  // shared textures only work on the graphics card the game uses
  void KeepAlive(std::stop_token stop);
  void UpdateShowSounds();
  bool WindowOn(const Slot& s) const;  // visible by config, not hidden by "hide all" / not in the game
  void UpdateLearning();
  void StartKeyboard();
  void StopKeyboard(const char* reason);
  void CheckKeyboard();
  void ForwardKey(const KeyboardCapture::Event& e);
  void UpdateShipLayout();
  void StoreLayout();
  void MarkDirty();
  void SaveIfIdle(bool force);
  void CreateTrayIcon();
  void ShowTrayMenu();
  static LRESULT CALLBACK HiddenWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

  std::atomic<bool>& quit_;
  AppConfig cfg_;
  WindowConfig menuCfg_;
  D3D d3d_;
  HotkeyManager hotkeys_;
  bool hotkeysActive_ = false;
  HWND foreground_ = nullptr;  // last seen foreground window + whether it is the game
  bool gameFocused_ = false;
  DWORD gamePid_ = 0;          // process the layer runs in (0 = no VR connection)
  JoystickManager joysticks_;
  KeyboardCapture keyboard_;
  ShipTracker ships_;
  std::string activeLayout_;
  std::string lastShip_;  // last real ship (not SRV / fighter / on foot / taxi)
  int keyboardSlot_ = -1;   // slot receiving the PC keyboard, -1 = keyboard mode off
  int lastMouseSlot_ = -1;  // program window clicked last in VR
  HWND keyTarget_ = nullptr;
  BYTE keyState_[256]{};    // keys forwarded to the target (for ToUnicodeEx and key repeat)
  Sounds sounds_;
  gaze::Reader gaze_;  // which windows the layer really draws (for the show / hide sounds)
  ipc::SharedState shm_;
  std::atomic<uint64_t> lastTick_{0};  // GetTickCount64() of the last main loop pass
  std::jthread keepAlive_;             // after shm_: ends before the memory is unmapped
  HWND hwnd_ = nullptr;
  bool trayCreated_ = false;
  std::vector<Slot> slots_;
  std::unique_ptr<SettingsWindow> settings_;
  std::unique_ptr<VrMenu> vrMenu_;
  std::unique_ptr<MirrorWindow> mirror_;
  MirrorWindow::Source mirrorSource_;
  std::string mirrorStatus_;

  uint32_t appInstance_ = 0;
  uint32_t nextGeneration_ = 0;
  uint32_t placementSerial_ = 0;
  uint32_t recenterSerial_ = 0;
  bool allHidden_ = false;
  bool interactionEnabled_ = true;
  VrStatus vrStatus_;
  LUID gameGpu_{};    // graphics card of the game (0 = not connected)
  LUID failedGpu_{};  // could not switch to this one: do not try again every tick

  bool keyLearning_ = false, joyLearning_ = false;
  bool learnedReady_ = false, learnedCancelled_ = false;
  std::string learnedKey_;
  JoystickManager::Press learnedJoy_;
  bool keysDownAtStart_[256]{};

  bool loggedLook_ = false;  // last logged value of cfg_.lookToShow
  bool dirty_ = false;
  std::chrono::steady_clock::time_point dirtySince_{};
};
