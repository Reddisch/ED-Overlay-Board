#include "Config.h"

#include "JoystickManager.h"
#include "Lang.h"
#include "Log.h"

#include <algorithm>
#include <cmath>
#include <fstream>

using json = nlohmann::ordered_json;

namespace {

const char* const kEffectNames[] = {"none", "hologram", "zoom", "tv"};

Vec3 ReadVec3(const json& j, const char* key, Vec3 def) {
  if (!j.contains(key) || !j[key].is_array() || j[key].size() != 3) return def;
  return {j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>()};
}

double Round(float v, double step) {
  const double inv = std::round(1.0 / step);  // divide by an integer so 0.239 stays 0.239
  return std::round(v * inv) / inv;
}

json Vec3Json(const Vec3& v, double step) { return json::array({Round(v.x, step), Round(v.y, step), Round(v.z, step)}); }

}  // namespace

std::string WindowConfig::SourceKey() const {
  std::string k = type + "|" + processName + "|" + titleContains + "|" + titleExcludes + "|" + (hideTitleBar ? "1" : "0") + "|" +
                  (captureCursor ? "1" : "0") + "|" + folder + "|" + model;
  for (int v : trim) k += "|" + std::to_string(v);
  if (hasCrop)
    for (int v : crop) k += "|c" + std::to_string(v);
  for (const auto& i : images) k += "|" + i;
  return k;
}

void WindowConfig::TintFactor(float out[3]) const {
  const float b = std::clamp(brightness, 0.0f, 1.0f);
  for (int i = 0; i < 3; ++i) out[i] = std::clamp(tint[i], 0.0f, 1.0f) * b;
}

bool WindowConfig::Tinted() const {
  float f[3];
  TintFactor(f);
  return f[0] < 0.999f || f[1] < 0.999f || f[2] < 0.999f;
}

float WindowConfig::EffectiveOpacity() const { return transparent ? std::clamp(opacity, 0.05f, 1.0f) : 1.0f; }

bool AppConfig::Load(const std::filesystem::path& path) {
  file = path;
  std::ifstream in(path);
  if (!in) {
    Log("Config: cannot open {}", path.string());
    return false;
  }
  try {
    raw_ = json::parse(in, nullptr, /*allow_exceptions*/ true, /*ignore_comments*/ true);
  } catch (const std::exception& e) {
    Log("Config: parse error in {}: {}", path.string(), e.what());
    return false;
  }

  try {
    if (raw_.contains("settings")) {
      const auto& s = raw_["settings"];
      showCursor = s.value("showCursor", showCursor);
      haptics = s.value("haptics", haptics);
      clickVolume = s.value("clickVolume", clickVolume);
      showSoundVolume = s.value("showSoundVolume", showSoundVolume);
      showSoundOnLook = s.value("showSoundOnLook", showSoundOnLook);
      scaleSpeed = s.value("scaleSpeed", scaleSpeed);
      pushPullSpeed = s.value("pushPullSpeed", pushPullSpeed);
      swipeSpeed = s.value("swipeSpeed", swipeSpeed);
      lookToShow = s.value("lookToShow", lookToShow);
      lookMarginDeg = s.value("lookMarginDeg", lookMarginDeg);
      sharpness = s.value("sharpness", sharpness);
      pointerSmoothing = s.value("pointerSmoothing", pointerSmoothing);
      headAim = s.value("headAim", headAim);
      onlyInGame = s.value("onlyInGame", onlyInGame);
      hotkeysOnlyInGame = s.value("hotkeysOnlyInGame", hotkeysOnlyInGame);
      menuWidth = s.value("menuWidth", menuWidth);
      language = s.value("language", language);
      perShipLayouts = s.value("perShipLayouts", perShipLayouts);
      mirror = s.value("mirror", mirror);
      mirrorWidth = s.value("mirrorWidth", mirrorWidth);
      mirrorHeight = s.value("mirrorHeight", mirrorHeight);
      mirrorZoom = s.value("mirrorZoom", mirrorZoom);
    }

    shipLayouts.clear();
    const json layouts = raw_.value("shipLayouts", json::object());  // keep alive for items()
    for (const auto& [ship, ws] : layouts.items()) {
      if (!ws.is_object()) continue;
      auto& layout = shipLayouts[ship];
      for (const auto& [name, p] : ws.items()) {
        if (!p.is_object()) continue;
        ShipPlacement sp;
        sp.position = ReadVec3(p, "position", sp.position);
        sp.rotation = ReadVec3(p, "rotation", sp.rotation);
        sp.width = p.value("width", sp.width);
        sp.visible = p.value("visible", sp.visible);
        layout[name] = sp;
      }
    }

    windows.clear();
    for (const auto& w : raw_.value("windows", json::array())) {
      WindowConfig c;
      c.name = w.value("name", c.name);
      c.type = w.value("type", c.type);
      c.titleContains = w.value("titleContains", "");
      c.titleExcludes = w.value("titleExcludes", "");
      c.processName = w.value("processName", "");
      c.hideTitleBar = w.value("hideTitleBar", false);
      if (w.contains("trim") && w["trim"].is_array() && w["trim"].size() == 4)
        for (int i = 0; i < 4; ++i) c.trim[i] = w["trim"][i].get<int>();
      c.captureCursor = w.value("captureCursor", false);
      c.forwardClicks = w.value("forwardClicks", true);
      c.dragScroll = w.value("dragScroll", true);
      if (w.contains("crop") && w["crop"].is_array() && w["crop"].size() == 4) {
        c.hasCrop = true;
        for (int i = 0; i < 4; ++i) c.crop[i] = w["crop"][i].get<int>();
      }
      c.folder = w.value("folder", "");
      for (const auto& img : w.value("images", json::array())) c.images.push_back(img.get<std::string>());
      c.model = w.value("model", "");
      c.page = w.value("page", 0);
      c.frame = w.value("frame", c.frame);
      c.position = ReadVec3(w, "position", c.position);
      c.rotation = ReadVec3(w, "rotation", c.rotation);
      c.width = w.value("width", c.width);
      c.opacity = w.value("opacity", c.opacity);
      c.transparent = w.value("transparent", c.transparent);
      c.tint[0] = c.tint[1] = c.tint[2] = 1.0f;
      if (w.contains("tint") && w["tint"].is_array() && w["tint"].size() == 3)
        for (int i = 0; i < 3; ++i) c.tint[i] = w["tint"][i].get<float>();
      c.brightness = w.value("brightness", c.brightness);
      c.showEffect = 0;
      const std::string effect = w.value("effect", std::string("none"));
      for (int i = 0; i < static_cast<int>(std::size(kEffectNames)); ++i)
        if (effect == kEffectNames[i]) c.showEffect = i;
      c.visible = w.value("visible", c.visible);
      c.locked = w.value("locked", c.locked);
      if (w.contains("lookToShow")) c.lookToShow = w["lookToShow"].get<bool>() ? 1 : 0;
      windows.push_back(std::move(c));
    }

    bindings.clear();
    for (const auto& b : raw_.value("bindings", json::array())) {
      BindingConfig c;
      c.action = b.value("action", "");
      c.window = b.value("window", "");
      c.key = b.value("key", "");
      c.joystick = b.value("joystick", "");
      if (b.contains("buttons") && b["buttons"].is_array()) {
        for (const auto& n : b["buttons"])
          if (n.is_number_integer() && n.get<int>() > 0) c.buttons.push_back(n.get<int>());
      } else if (int n = b.value("button", 0); n > 0) {
        c.buttons.push_back(n);
      }
      bindings.push_back(std::move(c));
    }
  } catch (const std::exception& e) {
    Log("Config: invalid value in {}: {}", path.string(), e.what());
    return false;
  }

  Log("Config: loaded {} window(s), {} binding(s) from {}", windows.size(), bindings.size(), path.string());
  return true;
}

std::string BindingConfig::ButtonsText() const {
  std::string s;
  for (int b : buttons) {
    if (!s.empty()) s += " + ";
    const int hat = b - 1 - JoystickManager::kRealButtons;
    if (hat < 0 || b > JoystickManager::kButtons) {
      s += std::to_string(b);
      continue;
    }
    const char* const dirs[] = {T("oben", "up"), T("rechts", "right"), T("unten", "down"), T("links", "left")};
    s += hat < 4 ? "Hat " : "Hat " + std::to_string(hat / 4 + 1) + " ";
    s += dirs[hat % 4];
  }
  return s;
}

bool AppConfig::Save() {
  json s = json::object();
  s["showCursor"] = showCursor;
  s["haptics"] = haptics;
  s["clickVolume"] = Round(clickVolume, 0.01);
  s["showSoundVolume"] = Round(showSoundVolume, 0.01);
  s["showSoundOnLook"] = showSoundOnLook;
  s["scaleSpeed"] = Round(scaleSpeed, 0.01);
  s["pushPullSpeed"] = Round(pushPullSpeed, 0.01);
  s["swipeSpeed"] = Round(swipeSpeed, 0.01);
  s["lookToShow"] = lookToShow;
  s["lookMarginDeg"] = Round(lookMarginDeg, 0.1);
  s["sharpness"] = Round(sharpness, 0.01);
  s["pointerSmoothing"] = Round(pointerSmoothing, 0.01);
  s["headAim"] = headAim;
  s["onlyInGame"] = onlyInGame;
  s["hotkeysOnlyInGame"] = hotkeysOnlyInGame;
  s["menuWidth"] = Round(menuWidth, 0.001);
  if (!language.empty()) s["language"] = language;
  s["perShipLayouts"] = perShipLayouts;
  s["mirror"] = mirror;
  s["mirrorWidth"] = mirrorWidth;
  s["mirrorHeight"] = mirrorHeight;
  s["mirrorZoom"] = Round(mirrorZoom, 0.01);

  json ws = json::array();
  for (const auto& c : windows) {
    json w = json::object();
    w["name"] = c.name;
    w["type"] = c.type;
    if (c.type == "window") {
      if (!c.processName.empty()) w["processName"] = c.processName;
      if (!c.titleContains.empty()) w["titleContains"] = c.titleContains;
      if (!c.titleExcludes.empty()) w["titleExcludes"] = c.titleExcludes;
      w["hideTitleBar"] = c.hideTitleBar;
      if (c.trim[0] || c.trim[1] || c.trim[2] || c.trim[3])
        w["trim"] = json::array({c.trim[0], c.trim[1], c.trim[2], c.trim[3]});
      if (c.hasCrop) w["crop"] = json::array({c.crop[0], c.crop[1], c.crop[2], c.crop[3]});
      if (c.captureCursor) w["captureCursor"] = true;
      if (!c.forwardClicks) w["forwardClicks"] = false;
      if (!c.dragScroll) w["dragScroll"] = false;
    } else if (c.type == "model") {
      w["model"] = c.model;
    } else {
      if (!c.folder.empty()) w["folder"] = c.folder;
      if (!c.images.empty()) w["images"] = c.images;
      w["page"] = c.page;
      if (!c.frame) w["frame"] = false;
      if (!c.forwardClicks) w["forwardClicks"] = false;
    }
    w["position"] = Vec3Json(c.position, 0.001);
    w["rotation"] = Vec3Json(c.rotation, 0.1);
    w["width"] = Round(c.width, 0.001);
    if (c.opacity < 0.999f) w["opacity"] = Round(c.opacity, 0.01);
    if (!c.transparent) w["transparent"] = false;
    if (c.tint[0] < 0.999f || c.tint[1] < 0.999f || c.tint[2] < 0.999f)
      w["tint"] = json::array({Round(c.tint[0], 0.001), Round(c.tint[1], 0.001), Round(c.tint[2], 0.001)});
    if (c.brightness < 0.999f) w["brightness"] = Round(c.brightness, 0.01);
    if (c.showEffect > 0 && c.showEffect < static_cast<int>(std::size(kEffectNames)))
      w["effect"] = kEffectNames[c.showEffect];
    w["visible"] = c.visible;
    if (c.locked) w["locked"] = true;
    if (c.lookToShow >= 0) w["lookToShow"] = c.lookToShow == 1;
    ws.push_back(std::move(w));
  }

  json bs = json::array();
  for (const auto& b : bindings) {
    json j = json::object();
    j["action"] = b.action;
    if (!b.window.empty()) j["window"] = b.window;
    if (!b.key.empty()) j["key"] = b.key;
    if (!b.buttons.empty()) {
      j["joystick"] = b.joystick;
      if (b.buttons.size() == 1)
        j["button"] = b.buttons[0];
      else
        j["buttons"] = b.buttons;
    }
    bs.push_back(std::move(j));
  }

  json layouts = json::object();
  for (const auto& [ship, layout] : shipLayouts) {
    json l = json::object();
    for (const auto& [name, p] : layout)
      l[name] = {{"position", Vec3Json(p.position, 0.001)},
                 {"rotation", Vec3Json(p.rotation, 0.1)},
                 {"width", Round(p.width, 0.001)},
                 {"visible", p.visible}};
    layouts[ship] = std::move(l);
  }

  raw_["settings"] = std::move(s);
  raw_["windows"] = std::move(ws);
  raw_["bindings"] = std::move(bs);
  raw_["shipLayouts"] = std::move(layouts);

  auto tmp = file;
  tmp += ".tmp";
  {
    std::ofstream out(tmp, std::ios::trunc);
    if (!out) {
      Log("Config: cannot write {}", tmp.string());
      return false;
    }
    out << raw_.dump(2) << "\n";
  }
  std::error_code ec;
  std::filesystem::rename(tmp, file, ec);
  if (ec) {
    Log("Config: cannot replace {}: {}", file.string(), ec.message());
    return false;
  }
  return true;
}
