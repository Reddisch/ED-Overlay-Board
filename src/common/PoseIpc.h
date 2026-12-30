#pragma once
// Read-only positions of the head and the overlay windows for other programs, written by the layer
// once per frame. ED Webradio uses it to let the radio sound from a "loudspeaker" window that is
// moved around in the cockpit with the controllers.
//
// All poses share one coordinate system, fixed to the cockpit: meters, right-handed, +X right, +Y up,
// -Z ahead. Its origin is up to the VR runtime, so only use positions relative to each other, e.g.
// window seen from the head = inverse(head orientation) * (window position - head position).
// The position of a window is its center.
//
// Same rules as GazeIpc.h: open read-only; an odd `sequence`, or one that changed during the read,
// means read again; a `heartbeat` (GetTickCount64()) older than ~1 s = the game is not running.
// Independent of the app <-> layer protocol in Ipc.h (no version coupling).

#include <windows.h>

#include <cstdint>

namespace poses {

constexpr uint32_t kMagic = 0x534F5045;  // "EPOS"
constexpr uint32_t kVersion = 1;
constexpr int kMaxWindows = 16;

inline constexpr wchar_t kMappingName[] = L"Local\\EDOverlayBoard.Poses.v1";

struct Entry {           // 112 bytes
  char name[64];         // window name from config.json (UTF-8, zero-terminated)
  uint32_t active;       // slot in use, the pose is valid (also while the window is hidden)
  uint32_t shown;        // drawn this frame
  float position[3];     // center of the window
  float orientation[4];  // quaternion x, y, z, w; the window faces its +Z
  float width, height;   // meters; height 0 = no picture yet
  uint32_t reserved;
};

struct State {                 // offsets: 0, 4, 8, 12, 16, 24, 28, 32, 44, 60, 64
  uint32_t magic;
  uint32_t version;
  volatile LONG sequence;      // odd while writing
  uint32_t count;              // number of entries (kMaxWindows)
  uint64_t heartbeat;          // GetTickCount64() of the last write, 0 = layer gone
  uint32_t headValid;          // the head is tracked
  uint32_t reserved0;
  float headPosition[3];
  float headOrientation[4];    // quaternion x, y, z, w; the view direction is -Z
  uint32_t reserved1;
  Entry windows[kMaxWindows];
};
static_assert(sizeof(Entry) == 112, "poses::Entry layout is part of the public format");
static_assert(sizeof(State) == 64 + 112 * kMaxWindows, "poses::State layout is part of the public format");

class Publisher {
 public:
  Publisher() = default;
  Publisher(const Publisher&) = delete;
  Publisher& operator=(const Publisher&) = delete;
  ~Publisher() { Close(); }

  // fn(State&) fills the entries; magic, version, sequence and heartbeat are handled here.
  template <class Fn>
  void Write(Fn&& fn) {
    if (!state_ && !Open()) return;
    InterlockedIncrement(&state_->sequence);  // odd: writing (full barrier)
    fn(*state_);
    state_->heartbeat = GetTickCount64();
    InterlockedIncrement(&state_->sequence);  // even: consistent again
  }

 private:
  bool Open() {
    if (failed_) return false;  // don't retry every frame
    mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(State), kMappingName);
    if (mapping_) state_ = static_cast<State*>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(State)));
    if (!state_) {
      Close();
      failed_ = true;
      return false;
    }
    state_->magic = kMagic;
    state_->version = kVersion;
    return true;
  }

  void Close() {
    if (state_) {
      state_->heartbeat = 0;  // readers that still hold the mapping see "gone" at once
      UnmapViewOfFile(state_);
    }
    if (mapping_) CloseHandle(mapping_);
    state_ = nullptr;
    mapping_ = nullptr;
  }

  HANDLE mapping_ = nullptr;
  State* state_ = nullptr;
  bool failed_ = false;
};

}  // namespace poses
