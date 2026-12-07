#pragma once

#include "controls_art.hpp"
#include "md3.hpp"
#include "armour_wear.hpp"
#include <span>

namespace vesper::vr {
inline constexpr auto relicSetPath =
    "prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";

struct RelicBatches {
  std::map<std::string, WorldMesh> meshes;
  std::map<std::string, std::vector<Vec3>> normals;
  void clear() {
    for (auto &[_, mesh] : meshes)
      mesh.clear();
    for (auto &[_, values] : normals)
      values.clear();
  }
};

class RelicWeapon {
  md3::Model model;
  std::vector<std::string> skins;
  std::vector<md3::Pose> rest;
  Vec3 origin{};
  static Vec3 vector(const md3::Vec3 &v) { return {v[0], v[1], v[2]}; }

public:
  Json entry;
  Vec3 centre{}, half{}, tip{};
  float extent = 0;

  RelicWeapon(const std::filesystem::path &path, const Json &row,
              const std::filesystem::path &setPath = relicSetPath, bool anchorAtGrip = true)
      : model(path), entry(row) {
    if (row.at("frames").get<size_t>() != model.frameCount())
      throw std::runtime_error("Wrong frame count for " + path.string());
    for (const auto &clip : row.at("clips")) {
      int start = clip.at("start"), count = clip.at("count");
      if (start < 0 || count < 1 || size_t(start) >= model.frameCount() ||
          size_t(count) > model.frameCount() - size_t(start))
        throw std::runtime_error("Invalid clip in " + path.string());
    }
    if (anchorAtGrip) origin = tag("tag_grip").value_or(Vec3{});
    Vec3 lo{1e8f, 1e8f, 1e8f}, hi{-1e8f, -1e8f, -1e8f};
    tip.z = 1e8f;
    const auto allowed = row.at("skins").get<std::set<std::string>>();
    for (size_t i = 0; i < model.surfaces().size(); ++i) {
      const auto &surface = model.surfaces()[i];
      if (surface.shaders.empty() || !allowed.contains(surface.shaders.front()))
        throw std::runtime_error("Unlisted MD3 skin in " + path.string());
      auto skin = std::filesystem::path(surface.shaders.front());
      if (skin.parent_path() != "skins" || skin.extension() != ".tga" ||
          skin.generic_string() != surface.shaders.front())
        throw std::runtime_error("Invalid relic skin path");
      skins.push_back(
          (setPath / skin).generic_string());
      rest.push_back(model.sample(i, 0));
      for (const auto &point : rest.back().positions) {
        auto p = vector(point) - origin;
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        if (p.z < tip.z)
          tip = p;
      }
    }
    centre = (hi + lo) * .5f;
    half = (hi - lo) * .5f;
    extent = 2 * std::max({half.x, half.y, half.z});
    if (!(extent > 0))
      throw std::runtime_error("Empty relic model " + path.string());
  }
  size_t frameCount() const noexcept { return model.frameCount(); }
  size_t surfaceCount() const noexcept { return model.surfaces().size(); }
  bool hasClip(std::string_view label) const {
    if (!entry.contains("clips") || !entry.at("clips").is_object())
      return false;
    return entry.at("clips").contains(std::string(label));
  }
  bool hasTag(std::string_view name) const { return tag(name, 0.f).has_value(); }
  int capacity() const {
    if (entry.contains("capacity") && entry.at("capacity").is_number_integer())
      return std::max(1, entry.at("capacity").get<int>());
    if (entry.contains("mechanism") && entry.at("mechanism").is_object() &&
        entry.at("mechanism").contains("capacity") &&
        entry.at("mechanism").at("capacity").is_number_integer())
      return std::max(1, entry.at("mechanism").at("capacity").get<int>());
    return 1;
  }
  std::optional<float> hiltSpanM() const {
    if (entry.contains("hilt_span_m") && entry.at("hilt_span_m").is_number()) {
      const float span = entry.at("hilt_span_m").get<float>();
      if (std::isfinite(span) && span > 0.f)
        return span;
    }
    return std::nullopt;
  }
  int boreCount() const {
    if (entry.contains("bore_count") && entry.at("bore_count").is_number_integer())
      return std::max(1, entry.at("bore_count").get<int>());
    if (entry.contains("muzzle_bore") && entry.at("muzzle_bore").is_object() &&
        entry.at("muzzle_bore").contains("bore_count") &&
        entry.at("muzzle_bore").at("bore_count").is_number_integer())
      return std::max(1, entry.at("muzzle_bore").at("bore_count").get<int>());
    return 1;
  }
  std::vector<Vec3> boreCentersNative() const {
    std::vector<Vec3> out;
    const Json *arr = nullptr;
    if (entry.contains("bore_centers_m") && entry.at("bore_centers_m").is_array())
      arr = &entry.at("bore_centers_m");
    else if (entry.contains("muzzle_bore") && entry.at("muzzle_bore").is_object() &&
             entry.at("muzzle_bore").contains("bore_centers_m") &&
             entry.at("muzzle_bore").at("bore_centers_m").is_array())
      arr = &entry.at("muzzle_bore").at("bore_centers_m");
    if (arr) {
      for (const auto &pt : *arr) {
        if (pt.is_array() && pt.size() >= 3) {
          const float mx = pt[0].get<float>();
          const float my = pt[1].get<float>();
          const float mz = pt[2].get<float>();
          if (std::isfinite(mx) && std::isfinite(my) && std::isfinite(mz))
            out.push_back(Vec3{-my, mz, -mx} - origin);
        }
      }
    }
    if (out.empty())
      out.push_back(tag("tag_muzzle").value_or(tip));
    return out;
  }
  float clipFrame(std::string_view label, float fraction) const {
    const auto &clips = entry.at("clips");
    auto clip = clips.find(std::string(label));
    if (clip == clips.end())
      return 0;
    return clip->at("start").get<int>() +
           std::clamp(fraction, 0.f, 1.f) * (clip->at("count").get<int>() - 1);
  }
  std::optional<Vec3> tag(std::string_view name, float frame = 0) const {
    frame = std::clamp(frame, 0.f, float(model.frameCount() - 1));
    auto first = size_t(frame),
         next = std::min(first + 1, model.frameCount() - 1);
    const auto &tags = model.tags(first);
    for (size_t i = 0; i < tags.size(); ++i) {
      if (tags[i].name != name)
        continue;
      const auto a = vector(tags[i].origin),
                 b = vector(model.tags(next)[i].origin);
      return a + (b - a) * (frame - first) - origin;
    }
    return {};
  }
  // Tag axes are authored in MD3 (+X forward, +Y left, +Z up). Each
  // basis vector from the reader already points into native model space.
  Vec3 tagDirection(std::string_view name, float frame, Vec3 offset) const {
    frame = std::clamp(frame, 0.f, float(model.frameCount() - 1));
    const auto first = size_t(frame),
               next = std::min(first + 1, model.frameCount() - 1);
    const auto &tags = model.tags(first);
    for (size_t i = 0; i < tags.size(); ++i) {
      if (tags[i].name != name)
        continue;
      auto basis = [&](size_t k) {
        const auto a = vector(tags[i].axes[k]),
                   b = vector(model.tags(next)[i].axes[k]);
        return a + (b - a) * (frame - first);
      };
      auto forward = iron::unit(basis(0), {0, 0, -1});
      auto left = iron::unit(basis(1) - forward * iron::dot(forward, basis(1)),
                             {-1, 0, 0});
      return forward * (-offset.z) + left * (-offset.x) +
             iron::cross(forward, left) * offset.y;
    }
    return offset;
  }
  int cylinderBaseIndex(float frame, int index) const {
    // The rearm take already contains a one-chamber turn, and the game commits
    // the new chamber index when that take starts.
    const auto &clips = entry.at("clips");
    if (!index && !clips.contains("breech_open"))
      return 0;
    const auto at = clips.find("rearm");
    if (at != clips.end() && frame >= at->at("start").get<int>() &&
        frame < at->at("start").get<int>() + at->at("count").get<int>())
      return index - 1;
    return index;
  }
  Pose groundPose(Vec3 ground) const {
    // Longitudinal axis is -Z in grip space, so lay the broad side on the
    // ground.
    return {ground + Vec3{0, half.x, 0}, iron::angles(0, 0, iron::pi / 2)};
  }
  Vec3 closestOnGround(Vec3 ground, Vec3 hand) const {
    auto pose = groundPose(ground);
    auto local = rotate(hands::inverse(pose.q), hand - pose.p);
    return hands::apply(pose, {std::clamp(local.x, -half.x, half.x),
                               std::clamp(local.y, -half.y, half.y),
                               std::clamp(local.z, -half.z, half.z)});
  }

  template <class Point, class Normal>
  void draw(RelicBatches &out, float frame, Point point, Normal normal,
            bool reflected = false, Vec3 tint = {1, 1, 1},
            int cylinderIndex = 0) const {
    // Transform each indexed vertex once. Keep the two stereo views on the same
    // sampled pose.
    std::vector<iron::WorldVertex> vertices;
    std::vector<Vec3> directions;
    for (size_t i = 0; i < rest.size(); ++i) {
      const auto &surface = model.surfaces()[i];
      md3::Pose motion;
      if (frame != 0)
        motion = model.sample(i, frame);
      const auto &pose = frame == 0 ? rest[i] : motion;
      vertices.resize(pose.positions.size());
      directions.resize(vertices.size());
      const auto step = surface.name == "weapon_cylinder"
                            ? cylinderBaseIndex(frame, cylinderIndex)
                            : 0;
      const auto pivot = step ? tag("tag_cylinder", frame).value() : Vec3{};
      const auto turn =
          step ? hands::axisAngle({0, 0, -1},
                                  step * 2 * iron::pi / capacity())
               : iron::Quaternion{};
      for (size_t j = 0; j < vertices.size(); ++j) {
        auto p = vector(pose.positions[j]) - origin;
        auto n = vector(pose.normals[j]);
        if (step) {
          p = pivot + rotate(turn, p - pivot);
          n = rotate(turn, n);
        }
        vertices[j] = {point(p), tint, surface.uv[j][0], surface.uv[j][1], 1};
        directions[j] = normal(p, n);
      }
      auto &mesh = out.meshes[skins[i]];
      auto &normals = out.normals[skins[i]];
      for (const auto &t : surface.triangles) {
        for (auto j : {t[0], t[reflected ? 2 : 1], t[reflected ? 1 : 2]}) {
          mesh.push_back(vertices[j]);
          normals.push_back(directions[j]);
        }
      }
    }
  }
  // Composite a mirror actor from the animated surface ranges for the worn slots.
  // The unrolled MD3 shares the same triangle ordering as the authored pieces.
  void drawPart(RelicBatches &out, Pose pose, float frame, size_t surfaceIndex,
                std::span<const std::array<size_t,2>> ranges, Vec3 tint, int durability = 100,
                float scale = 1.f, Vec3 offset = {}) const {
    const auto &surface = model.surfaces().at(surfaceIndex);
    md3::Pose animation;
    if (frame != 0) animation = model.sample(surfaceIndex, frame);
    const auto &sampled = frame == 0 ? rest.at(surfaceIndex) : animation;
    auto &mesh = out.meshes[skins.at(surfaceIndex)];
    auto &directions = out.normals[skins.at(surfaceIndex)];
    for (const auto &range : ranges) {
      size_t first = range.at(0), count = range.at(1);
      if (first > surface.triangles.size() || count > surface.triangles.size() - first)
        throw std::runtime_error("Invalid animated armour triangle range");
      for (size_t i = first; i < first + count; ++i) {
        const auto &triangle = surface.triangles[i];
        float wear = 1.f;
        if (durability < 100) {
          Vec3 centre{};
          for (auto v : triangle) centre = centre + vector(rest[surfaceIndex].positions[v]);
          wear = armourPanelTint(centre*(1.f/3), durability);
          if (!wear) continue;
        }
        for (auto v : triangle) {
          mesh.push_back({hands::apply(pose, (vector(sampled.positions[v]) + offset)*scale), tint*wear,
                          surface.uv[v][0], surface.uv[v][1], 1});
          directions.push_back(rotate(pose.q, vector(sampled.normals[v])));
        }
      }
    }
  }

  void placeArmour(RelicBatches &out, Pose pose, float size, bool centered, bool worn,
                   int durability) const {
    // Standalone armour is exported on the ground; the wear offset restores
    // the author's common mannequin origin for the paper doll.
    Vec3 offset = centered ? centre * -1.f : Vec3{};
    if (worn) offset.y += entry.at("wear_z_offset_m").get<float>();
    const std::array<size_t,2> range{0, model.surfaces().at(0).triangles.size()};
    drawPart(out, pose, 0, 0, {&range,1}, {1,1,1}, durability,
             centered ? size/extent : size, offset);
  }

  void place(RelicBatches &batches, Pose pose, float frame, float size = 1,
             bool centered = false, int cylinderIndex = 0) const {
    const auto scale = centered ? size / extent : size;
    draw(
        batches, frame,
        [&](Vec3 p) {
          return hands::apply(pose, (centered ? p - centre : p) * scale);
        },
        [&](Vec3, Vec3 n) { return rotate(pose.q, n); }, false, {1, 1, 1},
        cylinderIndex);
  }
};

class RelicWeapons {
  std::filesystem::path root;
  std::map<std::string, Json> rows;
  mutable std::map<std::string, RelicWeapon> loaded;

public:
  explicit RelicWeapons(const std::filesystem::path &gameRoot)
      : root(gameRoot / relicSetPath) {
    std::ifstream in(root / "manifest.json");
    if (!in)
      throw std::runtime_error("Missing Infirmary Relic manifest: " +
                               root.string());
    const auto manifest = Json::parse(in);
    for (const auto &row : manifest.at("weapons")) {
      const auto id = row.at("slot_id").get<std::string>();
      const auto kind = row.at("class").get<std::string>();
      const auto path =
          std::filesystem::path(row.at("model").get<std::string>());
      if (id.empty() ||
          id.find_first_not_of("abcdefghijklmnopqrstuvwxyz_0123456789") !=
              id.npos ||
          (kind != "sword" && kind != "rifle" && kind != "pistol" &&
           kind != "polearm") ||
          path != std::filesystem::path("models") / kind / (id + ".md3") ||
          !rows.emplace(id, row).second)
        throw std::runtime_error("Invalid weapon entry in " + root.string());
    }
  }
  std::vector<std::string> weaponIds() const {
    std::vector<std::string> ids;
    ids.reserve(rows.size());
    for (const auto &[id, _] : rows)
      ids.push_back(id);
    return ids;
  }
  const RelicWeapon *get(const std::string &slot) const {
    auto row = rows.find(slot);
    if (row == rows.end())
      return nullptr;
    auto found = loaded.find(slot);
    if (found != loaded.end())
      return &found->second;
    return &loaded
                .try_emplace(slot,
                             root / row->second.at("model").get<std::string>(),
                             row->second)
                .first->second;
  }
};
} // namespace vesper::vr
