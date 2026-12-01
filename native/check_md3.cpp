#include "md3.hpp"
#include "relic_tga.hpp"
#include "relic_weapons.hpp"
#include "vr_inventory.hpp"
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <random>
#include <stdexcept>
#include <vector>
using namespace vesper::md3;
namespace {
void require(bool b, const char *why) {
  if (!b)
    throw std::runtime_error(why);
}
uint32_t u32(const std::vector<unsigned char> &b, size_t p) {
  return b.at(p) | (uint32_t(b.at(p + 1)) << 8) |
         (uint32_t(b.at(p + 2)) << 16) | (uint32_t(b.at(p + 3)) << 24);
}
void put32(std::vector<unsigned char> &b, size_t p, uint32_t x) {
  for (int i = 0; i < 4; i++)
    b.at(p + i) = x >> (i * 8);
}
float raw16(const std::vector<unsigned char> &b, size_t p) {
  uint16_t q = b.at(p) | (uint16_t(b.at(p + 1)) << 8);
  return std::bit_cast<int16_t>(q) / 2048.f;
}
bool close(float a, float b) { return std::abs(a - b) < .0001f; }
struct TempDirectory {
  std::filesystem::path path;
  TempDirectory() {
    std::random_device random;
    for (int tries = 0; tries < 128; ++tries) {
      path = std::filesystem::temp_directory_path() /
             ("vesper-md3-test-" + std::to_string(random()) + "-" +
              std::to_string(random()));
      std::error_code ec;
      if (std::filesystem::create_directory(path, ec))
        return;
    }
    throw std::runtime_error("unable to create MD3 fixture directory");
  }
  ~TempDirectory() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
};
void exercise(const std::filesystem::path &root) {
  TempDirectory temporary;
  const auto base =
      root / "prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
  std::ifstream manifestFile(base / "manifest.json");
  vesper::Json manifest = vesper::Json::parse(manifestFile);
  require(manifest.at("weapons").size() == 24, "expected 24 Infirmary weapons");
  vesper::Balance balance(root);
  vesper::Adventurer actor(balance);
  vesper::vr::Inventory inventory(root, actor);
  std::set<std::string> active, listed;
  for (unsigned i = 0; i < 256; ++i)
    active.insert(inventory.chestEquipment(i, false));
  require(active.size() == 24, "canonical active weapon pool is not 24");
  vesper::vr::RelicWeapons weapons(root);
  for (const auto &row : manifest.at("weapons")) {
    const auto id = row.at("slot_id").get<std::string>();
    require(listed.insert(id).second, "duplicate relic slot");
    require(!row.at("clips").empty(), "relic has no clips");
    const auto *weapon = weapons.get(id);
    require(weapon, "missing relic slot");
    require(weapon->tag("tag_grip").has_value() &&
                weapon->tag("tag_muzzle").has_value(),
            "missing weapon tags");
    for (const auto &[key, clip] : row.at("clips").items()) {
      const auto first = weapon->clipFrame(key, 0),
                 last = weapon->clipFrame(key, 1);
      require(close(first, clip.at("start").get<float>()) &&
                  close(last, first + clip.at("count").get<float>() - 1),
              "wrong clip endpoints");
      vesper::vr::RelicBatches batch;
      weapon->place(batch, {}, (first + last) * .5f);
      size_t vertices = 0;
      for (const auto &[skin, mesh] : batch.meshes) {
        require(std::filesystem::is_regular_file(root / skin),
                "missing relic texture");
        vertices += mesh.size();
        require(batch.normals.at(skin).size() == mesh.size(),
                "relic normal count mismatch");
      }
      require(vertices > 0, "empty relic posed mesh");
    }
  }
  require(listed == active, "relic slots differ from active weapon pool");
  const auto file = base / "models/pistol/baroness_glass.md3";
  Model m(file);
  require(m.frameCount() > 1 && m.frames().size() == m.frameCount(),
          "animated model frames missing");
  require(!m.surfaces().empty() && !m.tags(0).empty(),
          "surfaces or grip tags missing");
  bool changed = false;
  for (size_t s = 0; s < m.surfaces().size(); s++) {
    const auto &surf = m.surfaces()[s];
    require(!surf.shaders.empty() && !surf.uv.empty() &&
                !surf.triangles.empty(),
            "empty surface");
    for (const auto &shader : surf.shaders)
      require(std::filesystem::is_regular_file(base / shader),
              "missing shader skin");
    const auto a = m.sample(s, 0), b = m.sample(s, 1), mid = m.sample(s, .5f),
               lo = m.sample(s, -5), hi = m.sample(s, 1e6f),
               last = m.sample(s, float(m.frameCount() - 1));
    require(a.positions.size() == surf.uv.size() &&
                a.normals.size() == a.positions.size(),
            "vertex count mismatch");
    for (size_t i = 0; i < a.positions.size(); i++) {
      float n = 0;
      for (int k = 0; k < 3; k++) {
        require(close(mid.positions[i][k],
                      (a.positions[i][k] + b.positions[i][k]) * .5f),
                "interpolation differs");
        require(close(lo.positions[i][k], a.positions[i][k]) &&
                    close(hi.positions[i][k], last.positions[i][k]),
                "frame clamp differs");
        n += mid.normals[i][k] * mid.normals[i][k];
      }
      require(std::abs(n - 1) < .001f, "normal is not unit length");
    }
    for (size_t f = 1; f < m.frameCount(); ++f) {
      const auto q = m.sample(s, float(f));
      for (size_t i = 0; i < q.positions.size(); ++i)
        for (int k = 0; k < 3; ++k)
          changed |= std::abs(q.positions[i][k] - a.positions[i][k]) > .0001f;
    }
  }
  require(changed, "all animation frames are static");
  std::ifstream in(file, std::ios::binary);
  std::vector<unsigned char> data((std::istreambuf_iterator<char>(in)), {});
  const auto surface = u32(data, 100);
  const auto xyz = surface + u32(data, surface + 100);
  const auto pose = m.sample(0, 0);
  require(close(pose.positions[0][0], -raw16(data, xyz + 2)) &&
              close(pose.positions[0][1], raw16(data, xyz + 4)) &&
              close(pose.positions[0][2], -raw16(data, xyz)),
          "axis conversion or 32 units per metre wrong");
  const float lat = data.at(xyz + 7) * (6.28318530718f / 256.f),
              lng = data.at(xyz + 6) * (6.28318530718f / 256.f);
  require(close(pose.normals[0][0], -std::sin(lat) * std::sin(lng)) &&
              close(pose.normals[0][1], std::cos(lng)) &&
              close(pose.normals[0][2], -std::cos(lat) * std::sin(lng)),
          "packed normal decoding wrong");
  auto tmp = temporary.path / "corrupt.md3";
  auto reject = [&](const std::vector<unsigned char> &b) {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f.write((const char *)b.data(), b.size());
    f.close();
    bool rejected = false;
    try {
      Model bad(tmp);
    } catch (const std::exception &) {
      rejected = true;
    }
    require(rejected, "malformed model accepted");
  };
  auto b = data;
  b[0] = 'X';
  reject(b);
  b = data;
  b.resize(107);
  reject(b);
  b = data;
  put32(b, 100, 0xfffffff0u);
  reject(b);
  b = data;
  put32(b, 96, 108u);
  reject(b);
  b = data;
  put32(b, surface + 88, 0xfffffff0u);
  reject(b);
  b = data;
  put32(b, surface + u32(b, surface + 88), 0xffffffffu);
  reject(b);
  std::filesystem::remove(tmp);
  // Four asymmetric RGBA corners detect mirrored or vertically flipped skins.
  const std::array<std::array<unsigned char, 4>, 4> pixels = {
      {{255, 0, 0, 50},
       {0, 255, 0, 100},
       {0, 0, 255, 150},
       {255, 255, 0, 200}}};
  auto imagePath = temporary.path / "skin.tga";
  for (bool alpha : {false, true})
    for (bool top : {false, true})
      for (bool right : {false, true}) {
        std::vector<unsigned char> tga(18);
        tga[2] = 2;
        tga[12] = 2;
        tga[14] = 2;
        tga[16] = alpha ? 32 : 24;
        tga[17] = (top ? 0x20 : 0) | (right ? 0x10 : 0);
        for (int sy = 0; sy < 2; sy++)
          for (int sx = 0; sx < 2; sx++) {
            const auto &c =
                pixels[(top ? sy : 1 - sy) * 2 + (right ? 1 - sx : sx)];
            tga.insert(tga.end(), {c[2], c[1], c[0]});
            if (alpha)
              tga.push_back(c[3]);
          }
        std::ofstream f(imagePath, std::ios::binary | std::ios::trunc);
        f.write((const char *)tga.data(), tga.size());
        f.close();
        const auto decoded = vesper::vr::decodeRelicTga(imagePath);
        require(decoded.width == 2 && decoded.height == 2, "TGA dimensions");
        for (int i = 0; i < 4; i++)
          for (int c = 0; c < 4; c++)
            require(decoded.pixels[i * 4 + c] ==
                        (c == 3 && !alpha ? 255 : pixels[i][c]),
                    "TGA orientation or alpha incorrect");
      }
  std::filesystem::remove(imagePath);
  bool bad = false;
  try {
    m.sample(0, std::numeric_limits<float>::quiet_NaN());
  } catch (const std::exception &) {
    bad = true;
  }
  require(bad, "NaN frame accepted");
}
} // namespace
int main(int argc, char **argv) {
  try {
    require(argc == 2, "expected asset root");
    exercise(argv[1]);
    std::cout << "MD3 checks passed\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
