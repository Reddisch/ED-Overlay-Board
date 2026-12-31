#pragma once

#include "ContentSource.h"
#include "D3D.h"
#include "WindowCaptureSource.h"

#include <dxgi1_2.h>
#include <windows.h>

#include <chrono>
#include <string>
#include <vector>

struct ImGuiContext;
class App;

struct ActionDef {
  const char* id;
  const char* labelDe;
  const char* labelEn;
  bool needsWindow;
  const char* Label() const;  // in the current UI language
};
extern const ActionDef kActions[];
extern const int kActionCount;

// Desktop settings window (Dear ImGui on D3D11). Closing it only hides it.
class SettingsWindow {
 public:
  explicit SettingsWindow(App& app);
  ~SettingsWindow();
  void Show();
  bool Visible() const;
  void Frame();  // renders one frame when visible

 private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  void CreateRenderTarget();
  void Draw();
  void DrawWindowsTab();
  void DrawBindingsTab();
  void DrawGeneralTab();
  void DrawShipLayouts();
  void DrawMirror();
  void DrawStatusTab();

  App& app_;
  HWND hwnd_ = nullptr;
  // own references: stays on its graphics card when the app follows the game to another one
  winrt::com_ptr<ID3D11Device> device_;
  winrt::com_ptr<ID3D11DeviceContext> context_;
  winrt::com_ptr<IDXGISwapChain1> swapchain_;
  winrt::com_ptr<ID3D11RenderTargetView> rtv_;
  ImGuiContext* ctx_ = nullptr;
  float scale_ = 1.0f;
  UINT resizeW_ = 0, resizeH_ = 0;

  int selected_ = 0;
  int titleLanguage_ = -1;  // language of the window caption (-1 = not set yet)
  int learningBinding_ = -1;
  int forceTab_ = -1;  // EDOB_GUI_TAB=0..3: open on that tab (screenshots for the docs)
  bool learningJoystick_ = false;
  std::string nameBeforeEdit_;
  std::vector<WindowCaptureSource::WindowInfo> windowList_;
  std::vector<std::string> models_;  // 3D models to choose from (read when the list opens)
};

// VR quick menu: rendered off-screen with Dear ImGui and shown in VR like any other window.
// The layer sends pointer/click/wheel events for it through shared memory.
class VrMenu : public ContentSource {
 public:
  static constexpr uint32_t kWidth = 1000;
  static constexpr uint32_t kMinHeight = 500;   // the height follows the content (no scrollbar)
  static constexpr float kHeaderHeight = 82.0f;  // hand tracking grabs here instead of clicking

  explicit VrMenu(App& app);
  ~VrMenu() override;

  ID3D11Texture2D* Update(bool& changed) override;
  std::string Status() const override;
  float HeaderFraction() const { return kHeaderHeight / static_cast<float>(height_); }

  void SetPointer(bool active, float x, float y) override;
  void AddButton(bool down) override;
  void AddWheel(float steps) override;

 private:
  void Draw();
  bool Resize(uint32_t height);

  App& app_;
  ImGuiContext* ctx_ = nullptr;
  winrt::com_ptr<ID3D11Texture2D> texture_;
  winrt::com_ptr<ID3D11RenderTargetView> rtv_;
  std::chrono::steady_clock::time_point lastRender_{};
  bool inputPending_ = true;
  bool pointerWasActive_ = false;
  uint32_t height_ = 820;
  float neededHeight_ = 0.0f;  // content height measured in the last Draw()
  int tintWindow_ = 0;  // window whose filter color / brightness the menu edits
};
