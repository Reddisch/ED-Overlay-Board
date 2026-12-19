#include "WindowCaptureSource.h"

#include "Lang.h"
#include "Log.h"
#include "Util.h"

#include <dwmapi.h>
#include <shellscalingapi.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.DirectX.h>

#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>

#include <algorithm>
#include <cmath>

namespace wgc = winrt::Windows::Graphics::Capture;
using winrt::Windows::Graphics::DirectX::DirectXPixelFormat;
using namespace std::chrono_literals;

namespace {

// "Compass; Map" -> {"Compass", "Map"}
std::vector<std::wstring> SplitTexts(const std::wstring& s) {
  std::vector<std::wstring> out;
  for (size_t pos = 0; pos <= s.size();) {
    const size_t end = std::min(s.find(L';', pos), s.size());
    const size_t b = s.find_first_not_of(L" \t", pos);
    if (b < end) out.push_back(s.substr(b, s.find_last_not_of(L" \t", end - 1) - b + 1));
    pos = end + 1;
  }
  return out;
}

bool IsCandidateWindow(HWND hwnd) {
  if (!IsWindowVisible(hwnd) || hwnd == GetConsoleWindow()) return false;
  BOOL cloaked = FALSE;
  DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
  if (cloaked) return false;
  DWORD pid = 0;
  GetWindowThreadProcessId(hwnd, &pid);
  return pid != GetCurrentProcessId();
}

}  // namespace

std::vector<WindowCaptureSource::WindowInfo> WindowCaptureSource::ListWindows() {
  std::vector<WindowInfo> out;
  EnumWindows(
      [](HWND hwnd, LPARAM lp) -> BOOL {
        auto& v = *reinterpret_cast<std::vector<WindowInfo>*>(lp);
        if (!IsCandidateWindow(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
        wchar_t title[512]{};
        GetWindowTextW(hwnd, title, static_cast<int>(std::size(title)));
        if (title[0] == 0) return TRUE;
        v.push_back({WideToUtf8(title), WideToUtf8(ProcessFileName(hwnd))});
        return TRUE;
      },
      reinterpret_cast<LPARAM>(&out));
  return out;
}

std::string WindowCaptureSource::Status() const {
  if (title_.empty() && process_.empty()) return T("kein Programm/Titel eingestellt", "no program/title set");
  if (capture_.session && hasFrame_) return T("erfasst \"", "capturing \"") + capturedTitle_ + "\"";
  if (capture_.session)
    return T("verbunden mit \"", "connected to \"") + capturedTitle_ +
           T("\", wartet auf Bild (minimiert?)", "\", waiting for a picture (minimized?)");
  return T("wartet auf Fenster", "waiting for the window");
}

WindowCaptureSource::WindowCaptureSource(D3D& d3d, const WindowConfig& cfg)
    : d3d_(d3d),
      name_(Utf8ToWide(cfg.name)),
      title_(Utf8ToWide(cfg.titleContains)),
      process_(Utf8ToWide(cfg.processName)),
      excludes_(SplitTexts(Utf8ToWide(cfg.titleExcludes))),
      hideTitleBar_(cfg.hideTitleBar),
      hasCrop_(cfg.hasCrop),
      captureCursor_(cfg.captureCursor) {
  std::copy(std::begin(cfg.crop), std::end(cfg.crop), crop_);
  std::copy(std::begin(cfg.trim), std::end(cfg.trim), trim_);
  if (title_.empty() && process_.empty())
    Log("Window '{}': neither 'titleContains' nor 'processName' is set - nothing to capture", cfg.name);
}

WindowCaptureSource::~WindowCaptureSource() { StopCapture(); }

bool WindowCaptureSource::Excluded(const std::wstring& title) const {
  return std::any_of(excludes_.begin(), excludes_.end(), [&](const auto& e) { return ContainsI(title, e); });
}

HWND WindowCaptureSource::FindTarget() const {
  if (title_.empty() && process_.empty()) return nullptr;
  struct Ctx {
    const WindowCaptureSource* self;
    HWND found;
  } ctx{this, nullptr};

  EnumWindows(
      [](HWND hwnd, LPARAM lp) -> BOOL {
        auto& c = *reinterpret_cast<Ctx*>(lp);
        if (!IsCandidateWindow(hwnd)) return TRUE;
        wchar_t title[512]{};
        GetWindowTextW(hwnd, title, static_cast<int>(std::size(title)));
        if (title[0] == 0) return TRUE;
        if (!c.self->title_.empty() && !ContainsI(title, c.self->title_)) return TRUE;
        if (c.self->Excluded(title)) return TRUE;
        if (!c.self->process_.empty() && !ContainsI(ProcessFileName(hwnd), c.self->process_)) return TRUE;
        c.found = hwnd;
        return FALSE;
      },
      reinterpret_cast<LPARAM>(&ctx));
  return ctx.found;
}

void WindowCaptureSource::Capture::Open(D3D& d3d, HWND hwnd, bool cursor) {
  auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
  winrt::check_hresult(
      interop->CreateForWindow(hwnd, winrt::guid_of<wgc::GraphicsCaptureItem>(), winrt::put_abi(item)));
  size = item.Size();
  pool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(d3d.WinRTDevice(),
                                                             DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, size);
  session = pool.CreateCaptureSession(item);
  try {
    session.IsCursorCaptureEnabled(cursor);
  } catch (...) {
  }
  try {
    session.IsBorderRequired(false);  // Windows 11: no yellow capture border
  } catch (...) {
  }
  session.StartCapture();
}

void WindowCaptureSource::Capture::Close() {
  try {
    if (session) session.Close();
    if (pool) pool.Close();
  } catch (...) {
  }
  session = nullptr;
  pool = nullptr;
  item = nullptr;
}

winrt::com_ptr<ID3D11Texture2D> WindowCaptureSource::Capture::NextFrame(D3D& d3d, int& w, int& h,
                                                                        wgc::Direct3D11CaptureFrame& keep) {
  keep = nullptr;
  while (auto next = pool.TryGetNextFrame()) keep = next;  // only the newest frame matters
  if (!keep) return nullptr;
  const auto content = keep.ContentSize();
  auto access = keep.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
  winrt::com_ptr<ID3D11Texture2D> src;
  winrt::check_hresult(access->GetInterface(__uuidof(ID3D11Texture2D), src.put_void()));
  D3D11_TEXTURE2D_DESC sd{};
  src->GetDesc(&sd);
  w = std::min<int>(content.Width, static_cast<int>(sd.Width));
  h = std::min<int>(content.Height, static_cast<int>(sd.Height));
  if (content.Width != size.Width || content.Height != size.Height) {  // for the next frames; src stays valid
    size = content;
    pool.Recreate(d3d.WinRTDevice(), DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, size);
  }
  return src;
}

bool WindowCaptureSource::StartCapture(HWND hwnd) {
  try {
    capture_.Open(d3d_, hwnd, captureCursor_);
    hwnd_ = hwnd;
    hasFrame_ = false;

    wchar_t title[256]{};
    GetWindowTextW(hwnd, title, static_cast<int>(std::size(title)));
    capturedTitle_ = WideToUtf8(title);
    Log("Window '{}': capturing \"{}\" ({}x{})", WideToUtf8(name_), capturedTitle_, capture_.size.Width,
        capture_.size.Height);
    return true;
  } catch (const winrt::hresult_error& e) {
    Log("Window '{}': capture failed: {}", WideToUtf8(name_), WideToUtf8(e.message()));
    StopCapture();
    return false;
  }
}

void WindowCaptureSource::StopCapture() {
  ClosePopups();
  capture_.Close();
  hwnd_ = nullptr;
  hasFrame_ = false;
  pointerHwnd_ = pressHwnd_ = pointerRoot_ = pressRoot_ = nullptr;
  pointerIn_ = pressed_ = dragging_ = false;
}

ID3D11Texture2D* WindowCaptureSource::Placeholder(bool& changed) {
  if (!placeholder_ || placeholderEnglish_ != i18n::English()) {
    placeholderEnglish_ = i18n::English();
    placeholderShown_ = false;
    std::wstring what = !process_.empty() ? process_ : (L"\"" + title_ + L"\"");
    placeholder_ = d3d_.CreateTextTexture(
        name_, T(L"Warte auf Fenster: ", L"Waiting for window: ") + what +
                   T(L"\n\nProgramm starten und darauf achten, dass das Fenster nicht minimiert ist. "
                     L"Zum Verschieben am Rand oder mit dem Grip-Knopf greifen.",
                     L"\n\nStart the program and make sure the window is not minimized. "
                     L"Grab this panel at its border or with the grip button to move it."));
  }
  if (!placeholderShown_) {
    placeholderShown_ = true;
    changed = true;
  }
  return placeholder_.get();
}

// Which part of the captured frame to show: optionally only the client area (no title bar),
// then trim margins, then the legacy crop rectangle.
void WindowCaptureSource::ComputeRegion(int cw, int ch, int& x0, int& y0, int& w, int& h) const {
  x0 = 0;
  y0 = 0;
  w = cw;
  h = ch;
  if (hideTitleBar_ && hwnd_) {
    // The capture covers the DWM frame bounds; the client area is offset inside it.
    RECT frame{};
    RECT client{};
    POINT origin{0, 0};
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd_, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame))) &&
        GetClientRect(hwnd_, &client) && ClientToScreen(hwnd_, &origin) && client.right > 0 && client.bottom > 0) {
      x0 = std::clamp(static_cast<int>(origin.x - frame.left), 0, cw - 1);
      y0 = std::clamp(static_cast<int>(origin.y - frame.top), 0, ch - 1);
      w = std::min(static_cast<int>(client.right), cw - x0);
      h = std::min(static_cast<int>(client.bottom), ch - y0);
    }
  }
  // trim: left, top, right, bottom
  int l = std::max(0, trim_[0]), t = std::max(0, trim_[1]), r = std::max(0, trim_[2]), b = std::max(0, trim_[3]);
  if (l + r < w - 8) {
    x0 += l;
    w -= l + r;
  }
  if (t + b < h - 8) {
    y0 += t;
    h -= t + b;
  }
  if (hasCrop_) {
    int cx = std::clamp(crop_[0], 0, std::max(0, w - 1)), cy = std::clamp(crop_[1], 0, std::max(0, h - 1));
    x0 += cx;
    y0 += cy;
    w = std::min(crop_[2], w - cx);
    h = std::min(crop_[3], h - cy);
  }
}

// ---------------------------------------------------------------------------
// Popups: bookmark folders, menus, drop-down lists and dialogs are top-level windows of their own
// (owned by the program window), so they are missing in the capture of the program window.

std::vector<HWND> WindowCaptureSource::FindPopups() const {
  struct Ctx {
    HWND main;
    DWORD thread;
    bool modal;    // the main window is blocked by a dialog
    RECT nearby;   // main window plus a small margin
    std::vector<HWND> found;
  } ctx{hwnd_, GetWindowThreadProcessId(hwnd_, nullptr), !IsWindowEnabled(hwnd_), {}, {}};
  if (IsIconic(hwnd_) ||
      FAILED(DwmGetWindowAttribute(hwnd_, DWMWA_EXTENDED_FRAME_BOUNDS, &ctx.nearby, sizeof(ctx.nearby))))
    return {};
  InflateRect(&ctx.nearby, 16, 16);

  EnumWindows(
      [](HWND hwnd, LPARAM lp) -> BOOL {
        auto& c = *reinterpret_cast<Ctx*>(lp);
        if (hwnd == c.main || !IsWindowVisible(hwnd)) return TRUE;
        bool ours = false;
        HWND owner = hwnd;
        for (int depth = 0; depth < 16 && !ours && (owner = GetWindow(owner, GW_OWNER)) != nullptr; ++depth)
          ours = owner == c.main;
        if (!ours) {  // classic menus and the lists of combo boxes have no owner
          wchar_t cls[16]{};
          GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls)));
          ours = (wcscmp(cls, L"#32768") == 0 || wcscmp(cls, L"ComboLBox") == 0) &&
                 GetWindowThreadProcessId(hwnd, nullptr) == c.thread;
        }
        if (!ours || !IsCandidateWindow(hwnd)) return TRUE;
        // Windows with a title bar are tool windows / pop-outs standing on their own, unless they
        // are dialogs that block the main window.
        if ((GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CAPTION) == WS_CAPTION && !c.modal) return TRUE;
        RECT r{}, common{};
        GetWindowRect(hwnd, &r);
        if (r.right - r.left < 8 || r.bottom - r.top < 8) return TRUE;
        if (!c.modal && !IntersectRect(&common, &r, &c.nearby)) return TRUE;
        c.found.push_back(hwnd);
        return c.found.size() < 16;
      },
      reinterpret_cast<LPARAM>(&ctx));
  return ctx.found;
}

const WindowCaptureSource::Popup* WindowCaptureSource::FindPopup(HWND hwnd) const {
  for (const auto& p : popups_)
    if (p.hwnd == hwnd) return &p;
  return nullptr;
}

void WindowCaptureSource::ClosePopups() {
  for (auto& p : popups_) p.capture.Close();
  popups_.clear();
  composed_ = nullptr;
}

// Position in the picture = position on the desktop. A menu may reach beyond the program window
// (or the shown part of it): then it is moved inside as far as it fits.
bool WindowCaptureSource::PlacePopups() {
  RECT main{};
  if (FAILED(DwmGetWindowAttribute(hwnd_, DWMWA_EXTENDED_FRAME_BOUNDS, &main, sizeof(main)))) return false;
  bool moved = false;
  for (auto& p : popups_) {
    RECT f{};
    if (FAILED(DwmGetWindowAttribute(p.hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &f, sizeof(f)))) continue;
    const int x = std::max(0, std::min<int>(f.left - main.left - region_[0], region_[2] - (f.right - f.left)));
    const int y = std::max(0, std::min<int>(f.top - main.top - region_[1], region_[3] - (f.bottom - f.top)));
    moved |= x != p.x || y != p.y;
    p.frame = f;
    p.x = x;
    p.y = y;
    p.clickThrough = (GetWindowLongPtrW(p.hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT) != 0;
  }
  return moved;
}

bool WindowCaptureSource::UpdatePopups() {
  bool compose = false;
  const auto now = std::chrono::steady_clock::now();
  if (now >= nextPopupScan_) {
    nextPopupScan_ = now + 40ms;
    const auto found = FindPopups();
    std::vector<Popup> next;
    next.reserve(found.size());
    for (HWND h : found) {
      auto it = std::find_if(popups_.begin(), popups_.end(), [h](const Popup& p) { return p.hwnd == h; });
      if (it != popups_.end()) {
        compose |= it != popups_.begin();  // order may have changed
        next.push_back(std::move(*it));
        popups_.erase(it);
        continue;
      }
      Popup p;
      p.hwnd = h;
      try {
        p.capture.Open(d3d_, h, false);
        Log("Window '{}': popup 0x{:X} ({}x{})", WideToUtf8(name_), reinterpret_cast<uintptr_t>(h),
            p.capture.size.Width, p.capture.size.Height);
      } catch (const winrt::hresult_error& e) {
        Log("Window '{}': popup cannot be captured: {}", WideToUtf8(name_), WideToUtf8(e.message()));
        p.capture.Close();
        p.failed = true;
      }
      next.push_back(std::move(p));
    }
    for (auto& p : popups_) {  // closed or hidden
      p.capture.Close();
      compose = true;
    }
    popups_ = std::move(next);
    compose |= PlacePopups();
  }

  for (auto& p : popups_) {
    if (p.failed) continue;
    try {
      wgc::Direct3D11CaptureFrame frame{nullptr};
      int w = 0, h = 0;
      auto src = p.capture.NextFrame(d3d_, w, h, frame);
      if (!src || w <= 0 || h <= 0) continue;
      D3D11_TEXTURE2D_DESC td{};
      if (p.texture) p.texture->GetDesc(&td);
      if (td.Width != static_cast<UINT>(w) || td.Height != static_cast<UINT>(h))
        p.texture = d3d_.CreateTexture(static_cast<uint32_t>(w), static_cast<uint32_t>(h));
      if (!p.texture) continue;
      D3D11_BOX box{0, 0, 0, static_cast<UINT>(w), static_cast<UINT>(h), 1};
      d3d_.Context()->CopySubresourceRegion(p.texture.get(), 0, 0, 0, 0, src.get(), 0, &box);
      compose = true;
    } catch (const winrt::hresult_error& e) {
      Log("Window '{}': popup capture error: {}", WideToUtf8(name_), WideToUtf8(e.message()));
      p.capture.Close();
      p.texture = nullptr;
      p.failed = true;
      compose = true;
    }
  }
  return compose;
}

// ---------------------------------------------------------------------------
// Mouse input from VR. Sent as posted window messages: the game keeps the focus and the real
// mouse cursor does not move. Works with Qt (EDCoPilot), Win32 and most WPF/WinForms programs.

bool WindowCaptureSource::ToScreen(float u, float v, POINT& screen, HWND& root) const {
  if (!hwnd_ || !hasFrame_ || !IsWindow(hwnd_) || region_[2] <= 0 || region_[3] <= 0) return false;
  // The capture covers the DWM frame bounds (physical pixels; this process is per-monitor DPI aware).
  RECT frame{};
  if (FAILED(DwmGetWindowAttribute(hwnd_, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame)))) return false;
  const int x = static_cast<int>(std::clamp(u, 0.0f, 1.0f) * static_cast<float>(region_[2] - 1));
  const int y = static_cast<int>(std::clamp(v, 0.0f, 1.0f) * static_cast<float>(region_[3] - 1));
  // while the button is held the pointer stays with the window it was pressed in
  const Popup* popup = pressed_ ? FindPopup(pressRoot_) : nullptr;
  if (!pressed_)
    for (const auto& p : popups_)
      if (p.texture && !p.clickThrough && x >= p.x && y >= p.y && x < p.x + p.frame.right - p.frame.left &&
          y < p.y + p.frame.bottom - p.frame.top) {
        popup = &p;
        break;
      }
  if (popup) {
    root = popup->hwnd;
    screen = {popup->frame.left + x - popup->x, popup->frame.top + y - popup->y};
  } else {
    root = hwnd_;
    screen = {frame.left + region_[0] + x, frame.top + region_[1] + y};
  }
  return true;
}

HWND WindowCaptureSource::ChildAt(HWND root, POINT screen) {
  // deepest visible child window at that point (Qt/WPF UIs usually have just the top-level one)
  HWND target = root;
  for (int depth = 0; depth < 16; ++depth) {
    POINT pt = screen;
    ScreenToClient(target, &pt);
    HWND child = ChildWindowFromPointEx(target, pt, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
    if (!child || child == target) break;
    target = child;
  }
  return target;
}

POINT WindowCaptureSource::ToClient(HWND target, POINT screen) {
  POINT client = screen;
  ScreenToClient(target, &client);  // physical pixels
  // DPI-unaware / system-aware targets expect their own (scaled) coordinates
  UINT windowDpi = GetDpiForWindow(target);
  UINT monitorDpi = 96, dummy = 96;
  if (HMONITOR mon = MonitorFromPoint(screen, MONITOR_DEFAULTTONEAREST))
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &monitorDpi, &dummy);
  if (windowDpi && monitorDpi && windowDpi != monitorDpi) {
    client.x = MulDiv(client.x, static_cast<int>(windowDpi), static_cast<int>(monitorDpi));
    client.y = MulDiv(client.y, static_cast<int>(windowDpi), static_cast<int>(monitorDpi));
  }
  return client;
}

bool WindowCaptureSource::Post(HWND target, UINT msg, WPARAM wp, POINT client) {
  const LPARAM pos = MAKELPARAM(static_cast<int16_t>(client.x), static_cast<int16_t>(client.y));
  if (PostMessageW(target, msg, wp, pos)) return true;
  if (!postErrorLogged_)
    Log("Window '{}': mouse input could not be sent (error {}) - is the program running as administrator?",
        WideToUtf8(name_), GetLastError());
  postErrorLogged_ = true;
  return false;
}

// Programs that poll the real cursor (Qt, Tk, ...) get confused when a press and its release
// arrive far apart while the real mouse is somewhere else. So a tap is sent as one burst
// (move, down, up) on release, which every toolkit accepts as a click. When the pointer moves
// clearly while held it becomes either a swipe (scrolls the content like a touch screen, sent as
// mouse wheel messages) or - after holding still for a moment, or with swiping switched off - a
// real drag (down ... moves ... up) for sliders, scroll bars and text selection.
namespace {
constexpr auto kLongPress = 450ms;          // hold still this long before moving = mouse drag
constexpr float kSwipePixelsPerNotch = 60;  // at 96 dpi and speed 1: one wheel notch per 60 px
}  // namespace

void WindowCaptureSource::SetPointer(bool active, float x, float y) {
  POINT screen{};
  HWND root = nullptr;
  if (!active || !ToScreen(x, y, screen, root)) {
    pointerIn_ = false;
    return;
  }
  HWND target = dragging_ && IsWindow(pressHwnd_) ? pressHwnd_ : ChildAt(root, screen);
  const POINT client = ToClient(target, screen);
  const bool moved = client.x != pointerClient_.x || client.y != pointerClient_.y || target != pointerHwnd_;
  pointerHwnd_ = target;
  pointerRoot_ = root;
  pointerClient_ = client;
  pointerScreen_ = screen;
  pointerIn_ = true;

  if (swiping_) {
    SwipeTo(screen);
    return;
  }
  if (pressed_ && !dragging_) {
    const LONG dx = screen.x - pressScreen_.x, dy = screen.y - pressScreen_.y;
    const LONG threshold = std::max<LONG>(8, region_[2] / 50);  // ~2% of the width: absorbs pinch jitter
    if (dx * dx + dy * dy > threshold * threshold && IsWindow(pressHwnd_)) {
      if (swipeEnabled_ && std::chrono::steady_clock::now() - pressTime_ < kLongPress) {
        swiping_ = true;
        swipeLast_ = pressScreen_;  // the content follows the pointer from where it was pressed
        swipeLastTime_ = std::chrono::steady_clock::now();
        swipeVel_[0] = swipeVel_[1] = 0.0f;
        Log("Window '{}': swipe from ({}, {})", WideToUtf8(name_), pressClient_.x, pressClient_.y);
        SwipeTo(screen);
        return;
      }
      dragging_ = true;
      Post(pressHwnd_, WM_MOUSEMOVE, 0, pressClient_);
      Post(pressHwnd_, WM_LBUTTONDOWN, MK_LBUTTON, pressClient_);
      Log("Window '{}': drag from ({}, {})", WideToUtf8(name_), pressClient_.x, pressClient_.y);
      pointerHwnd_ = pressHwnd_;
      pointerClient_ = ToClient(pressHwnd_, screen);
      Post(pressHwnd_, WM_MOUSEMOVE, MK_LBUTTON, pointerClient_);
      return;
    }
  }
  if (dragging_ && moved) Post(pressHwnd_, WM_MOUSEMOVE, MK_LBUTTON, client);
}

// Pointer moved while swiping: scroll the content under the press point by the same distance.
void WindowCaptureSource::SwipeTo(POINT screen) {
  if (!IsWindow(pressHwnd_)) return;
  const auto now = std::chrono::steady_clock::now();
  const UINT dpi = std::max(96u, GetDpiForWindow(pressHwnd_));
  const float unitsPerPixel = WHEEL_DELTA * std::max(swipeSpeed_, 0.05f) / (kSwipePixelsPerNotch * dpi / 96.0f);
  // pointer down = content down = scroll up (positive wheel); pointer right = scroll left (negative)
  const float ux = -static_cast<float>(screen.x - swipeLast_.x) * unitsPerPixel;
  const float uy = static_cast<float>(screen.y - swipeLast_.y) * unitsPerPixel;
  swipeLast_ = screen;
  if (ux != 0.0f) PostWheel(pressHwnd_, pressScreen_, ux, true);
  if (uy != 0.0f) PostWheel(pressHwnd_, pressScreen_, uy, false);

  const float dt = std::max(0.005f, std::chrono::duration<float>(now - swipeLastTime_).count());
  swipeLastTime_ = now;
  swipeVel_[0] = swipeVel_[0] * 0.6f + (ux / dt) * 0.4f;
  swipeVel_[1] = swipeVel_[1] * 0.6f + (uy / dt) * 0.4f;
}

// After a swipe the content keeps scrolling for a moment and slows down (like on a phone).
void WindowCaptureSource::UpdateFling() {
  if (!flinging_) return;
  const auto now = std::chrono::steady_clock::now();
  const float dt = std::min(0.1f, std::chrono::duration<float>(now - flingLastTime_).count());
  flingLastTime_ = now;
  if (!IsWindow(flingHwnd_) || pressed_) {
    flinging_ = false;
    return;
  }
  for (int axis = 0; axis < 2; ++axis) {
    if (swipeVel_[axis] != 0.0f) PostWheel(flingHwnd_, flingScreen_, swipeVel_[axis] * dt, axis == 0);
    swipeVel_[axis] *= std::exp(-3.0f * dt);
  }
  if (std::hypot(swipeVel_[0], swipeVel_[1]) < 40.0f) flinging_ = false;
}

void WindowCaptureSource::AddButton(bool down) {
  if (down) {
    flinging_ = false;  // touching the content stops a fling
    if (pressed_ || !pointerIn_ || !IsWindow(pointerHwnd_)) return;
    pressed_ = true;
    dragging_ = swiping_ = false;
    pressHwnd_ = pointerHwnd_;
    pressRoot_ = pointerRoot_;
    pressClient_ = pointerClient_;
    pressScreen_ = pointerScreen_;
    pressTime_ = std::chrono::steady_clock::now();
    return;
  }
  if (!pressed_) return;
  pressed_ = false;
  if (!IsWindow(pressHwnd_)) {
    dragging_ = swiping_ = false;
    return;
  }
  if (swiping_) {
    swiping_ = false;
    const bool recent = std::chrono::steady_clock::now() - swipeLastTime_ < 100ms;
    if (recent && std::hypot(swipeVel_[0], swipeVel_[1]) > 300.0f) {
      flinging_ = true;
      flingHwnd_ = pressHwnd_;
      flingScreen_ = pressScreen_;
      flingLastTime_ = std::chrono::steady_clock::now();
    }
    return;
  }
  if (dragging_) {
    dragging_ = false;
    Post(pressHwnd_, WM_LBUTTONUP, 0, pointerHwnd_ == pressHwnd_ ? pointerClient_ : pressClient_);
    Log("Window '{}': drag to ({}, {})", WideToUtf8(name_), pointerClient_.x, pointerClient_.y);
    return;
  }
  const bool ok = Post(pressHwnd_, WM_MOUSEMOVE, 0, pressClient_) &&
                  Post(pressHwnd_, WM_LBUTTONDOWN, MK_LBUTTON, pressClient_) &&
                  Post(pressHwnd_, WM_LBUTTONUP, 0, pressClient_);
  if (ok)
    Log("Window '{}': click at ({}, {}) in window 0x{:X}", WideToUtf8(name_), pressClient_.x, pressClient_.y,
        reinterpret_cast<uintptr_t>(pressHwnd_));
}

namespace {
enum class Toolkit { Other, Tk, Sdl };
Toolkit ToolkitOf(HWND root) {
  wchar_t cls[64]{};
  GetClassNameW(root, cls, static_cast<int>(std::size(cls)));
  if (wcsncmp(cls, L"Tk", 2) == 0) return Toolkit::Tk;     // Tcl/Tk (Python tkinter): "TkTopLevel"
  if (wcscmp(cls, L"SDL_app") == 0) return Toolkit::Sdl;  // SDL2 (Kivy: EDCoPilot, pygame)
  return Toolkit::Other;
}
}  // namespace

// Tk does not scroll the window the wheel message was sent to but the one that is really on
// screen at the message's coordinates (WindowFromPoint). Behind the game that is the game, and
// the wheel is lost. Then the program window is brought to the top of the desktop without
// activating it: the game keeps the focus (in VR nobody sees the desktop).
void WindowCaptureSource::EnsureOnTopAt(HWND root, POINT screen) {
  HWND hit = WindowFromPoint(screen);
  if (!hit || GetAncestor(hit, GA_ROOT) == root) return;  // nothing (off screen) or already visible
  constexpr UINT kFlags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
  SetWindowPos(root, HWND_TOPMOST, 0, 0, 0, 0, kFlags);
  SetWindowPos(root, HWND_NOTOPMOST, 0, 0, 0, 0, kFlags);  // stays above the normal windows
  const auto now = std::chrono::steady_clock::now();
  if (now - lastRaiseLog_ > std::chrono::seconds(5)) {
    lastRaiseLog_ = now;
    Log("Window '{}': brought to the front of the desktop (covered at the scroll position), focus unchanged",
        WideToUtf8(name_));
  }
}

void WindowCaptureSource::PostWheel(HWND target, POINT screen, float units, bool horizontal) {
  float& accum = horizontal ? wheelAccumX_ : wheelAccum_;
  accum += units;
  HWND root = GetAncestor(target, GA_ROOT);
  const Toolkit tk = ToolkitOf(root);
  // SDL turns partial notches into 0, which Kivy reads as "scroll down" whatever the direction
  // (scrolling then jumps back and forth); old Tk handlers drop them. Whole notches only there.
  const int quantum = tk == Toolkit::Other ? 1 : WHEEL_DELTA;
  const int delta = static_cast<int>(accum / quantum) * quantum;
  if (delta == 0) return;
  accum -= static_cast<float>(delta);
  if (tk == Toolkit::Tk) EnsureOnTopAt(root, screen);
  // SDL/Kivy scroll at the last known mouse position, not at the wheel message's coordinates:
  // move the (virtual) mouse there first.
  if (tk == Toolkit::Sdl && !dragging_) Post(target, WM_MOUSEMOVE, 0, ToClient(target, screen));
  // the wheel messages carry screen coordinates (in the target's DPI view)
  POINT pt = screen;
  PhysicalToLogicalPointForPerMonitorDPI(target, &pt);
  const WPARAM wp = MAKEWPARAM(dragging_ ? MK_LBUTTON : 0, static_cast<WORD>(static_cast<int16_t>(delta)));
  PostMessageW(target, horizontal ? WM_MOUSEHWHEEL : WM_MOUSEWHEEL, wp,
               MAKELPARAM(static_cast<int16_t>(pt.x), static_cast<int16_t>(pt.y)));
  const auto now = std::chrono::steady_clock::now();
  if (now - lastWheelLog_ > std::chrono::seconds(1)) {
    lastWheelLog_ = now;
    Log("Window '{}': mouse wheel{} ({} units) in window 0x{:X}", WideToUtf8(name_), horizontal ? " (horizontal)" : "",
        delta, reinterpret_cast<uintptr_t>(target));
  }
}

void WindowCaptureSource::AddWheel(float steps) {
  if (!pointerIn_ || !IsWindow(pointerHwnd_)) return;
  flinging_ = false;
  PostWheel(pointerHwnd_, pointerScreen_, steps * WHEEL_DELTA, false);
}

void WindowCaptureSource::AddWheelX(float steps) {
  if (!pointerIn_ || !IsWindow(pointerHwnd_)) return;
  flinging_ = false;
  PostWheel(pointerHwnd_, pointerScreen_, steps * WHEEL_DELTA, true);
}

// PC keyboard mode: the window that has the keyboard focus inside the program (even while it is
// in the background), else the part that was clicked last in VR, else the main window.
HWND WindowCaptureSource::KeyboardTarget() const {
  if (!hwnd_ || !IsWindow(hwnd_)) return nullptr;
  auto inside = [&](HWND h) { return h && IsWindow(h) && (h == hwnd_ || IsChild(hwnd_, h)); };
  GUITHREADINFO gi{sizeof(gi)};
  if (GetGUIThreadInfo(GetWindowThreadProcessId(hwnd_, nullptr), &gi) && inside(gi.hwndFocus)) return gi.hwndFocus;
  if (inside(pressHwnd_)) return pressHwnd_;
  return hwnd_;
}

ID3D11Texture2D* WindowCaptureSource::Update(bool& changed) {
  changed = false;
  UpdateFling();

  if (capture_.session && !IsWindow(hwnd_)) {
    Log("Window '{}': target window closed", WideToUtf8(name_));
    StopCapture();
  }

  // Programs often set the final title only after their window has appeared.
  if (capture_.session && !excludes_.empty() && std::chrono::steady_clock::now() >= nextTitleCheck_) {
    nextTitleCheck_ = std::chrono::steady_clock::now() + 1s;
    wchar_t title[512]{};
    GetWindowTextW(hwnd_, title, static_cast<int>(std::size(title)));
    if (Excluded(title)) {
      Log("Window '{}': \"{}\" is excluded by its title now", WideToUtf8(name_), WideToUtf8(title));
      StopCapture();
      nextSearch_ = {};
    }
  }

  if (!capture_.session) {
    auto now = std::chrono::steady_clock::now();
    if (now >= nextSearch_) {
      nextSearch_ = now + 2s;
      if (HWND h = FindTarget()) StartCapture(h);
    }
  }

  bool compose = false;
  if (capture_.session) {
    try {
      wgc::Direct3D11CaptureFrame frame{nullptr};
      int cw = 0, ch = 0;
      if (auto src = capture_.NextFrame(d3d_, cw, ch, frame)) {
        int x0 = 0, y0 = 0, w = cw, h = ch;
        ComputeRegion(cw, ch, x0, y0, w, h);
        region_[0] = x0;
        region_[1] = y0;
        region_[2] = w;
        region_[3] = h;

        if (w > 0 && h > 0) {
          D3D11_TEXTURE2D_DESC td{};
          if (texture_) texture_->GetDesc(&td);
          if (!texture_ || td.Width != static_cast<UINT>(w) || td.Height != static_cast<UINT>(h))
            texture_ = d3d_.CreateTexture(static_cast<uint32_t>(w), static_cast<uint32_t>(h));
          if (texture_) {
            D3D11_BOX box{static_cast<UINT>(x0), static_cast<UINT>(y0), 0, static_cast<UINT>(x0 + w),
                          static_cast<UINT>(y0 + h), 1};
            d3d_.Context()->CopySubresourceRegion(texture_.get(), 0, 0, 0, 0, src.get(), 0, &box);
            hasFrame_ = true;
            placeholderShown_ = false;
            changed = true;
          }
        }
      }
      if (hasFrame_) compose = UpdatePopups();
    } catch (const winrt::hresult_error& e) {
      Log("Window '{}': capture error: {}", WideToUtf8(name_), WideToUtf8(e.message()));
      StopCapture();
    }
  }

  if (!hasFrame_ || !texture_) return Placeholder(changed);
  const bool overlay =
      std::any_of(popups_.begin(), popups_.end(), [](const Popup& p) { return p.texture != nullptr; });
  changed |= compose;
  if (!overlay) {
    composed_ = nullptr;
    return texture_.get();
  }
  if (changed || !composed_) {
    D3D11_TEXTURE2D_DESC td{}, cd{};
    texture_->GetDesc(&td);
    if (composed_) composed_->GetDesc(&cd);
    if (td.Width != cd.Width || td.Height != cd.Height)
      composed_ = d3d_.CreateTexture(td.Width, td.Height, nullptr, true);
    if (!composed_) return texture_.get();
    d3d_.Context()->CopyResource(composed_.get(), texture_.get());
    for (auto p = popups_.rbegin(); p != popups_.rend(); ++p)  // topmost last
      if (p->texture) d3d_.BlendAt(composed_.get(), p->texture.get(), p->x, p->y);
  }
  return composed_.get();
}
