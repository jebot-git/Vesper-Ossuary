#include "md3.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace vesper::md3 {
namespace {
using Bytes = std::vector<uint8_t>;
void span(const Bytes &b, std::size_t off, std::size_t count, std::size_t end) {
  if (end > b.size() || off > end || count > end - off)
    throw std::runtime_error("Invalid MD3 offset or truncated data");
}
uint32_t u32(const Bytes &b, std::size_t off, std::size_t end) {
  span(b, off, 4, end);
  return uint32_t(b[off]) | (uint32_t(b[off + 1]) << 8) |
         (uint32_t(b[off + 2]) << 16) | (uint32_t(b[off + 3]) << 24);
}
int16_t i16(const Bytes &b, std::size_t off, std::size_t end) {
  span(b, off, 2, end);
  uint16_t v = uint16_t(b[off]) | (uint16_t(b[off + 1]) << 8);
  return std::bit_cast<int16_t>(v);
}
float f32(const Bytes &b, std::size_t off, std::size_t end) {
  float x = std::bit_cast<float>(u32(b, off, end));
  if (!std::isfinite(x))
    throw std::runtime_error("Nonfinite MD3 value");
  return x;
}
std::string str(const Bytes &b, std::size_t off, std::size_t n,
                std::size_t end) {
  span(b, off, n, end);
  std::size_t i = 0;
  while (i < n && b[off + i])
    ++i;
  return std::string(reinterpret_cast<const char *>(b.data() + off), i);
}
Vec3 direction(Vec3 v) { return {-v[1], v[2], -v[0]}; }
Vec3 point(const Bytes &b, std::size_t off, std::size_t end) {
  return direction({f32(b, off, end) / 32.f, f32(b, off + 4, end) / 32.f,
                    f32(b, off + 8, end) / 32.f});
}
// Chunks may appear in a different order between exporters. Require the
// nonempty regions to be disjoint and inside their parent before decoding.
void layout(
    std::size_t end,
    std::initializer_list<std::pair<std::size_t, std::size_t>> sections) {
  std::vector<std::pair<std::size_t, std::size_t>> ranges;
  for (auto [off, size] : sections) {
    if (off > end || size > end - off)
      throw std::runtime_error("Invalid MD3 section");
    if (size)
      ranges.emplace_back(off, off + size);
  }
  std::sort(ranges.begin(), ranges.end());
  std::size_t cursor = 108;
  for (auto [begin, finish] : ranges) {
    if (begin < cursor)
      throw std::runtime_error("Overlapping MD3 sections");
    cursor = finish;
  }
}
float sine(unsigned phase) {
  static const auto table = [] {
    std::array<float, 256> result{};
    for (size_t i = 0; i < result.size(); ++i)
      result[i] = std::sin(float(i) * (6.28318530718f / 256.f));
    return result;
  }();
  return table[phase & 255];
}
} // namespace
Model::Model(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in)
    throw std::runtime_error("Cannot open MD3: " + path.string());
  const auto length = in.tellg();
  if (length < 108 ||
      static_cast<uint64_t>(length) > std::numeric_limits<int32_t>::max())
    throw std::runtime_error("Invalid MD3 file size: " + path.string());
  bytes_.resize(static_cast<size_t>(length));
  in.seekg(0);
  if (!in.read(reinterpret_cast<char *>(bytes_.data()), length))
    throw std::runtime_error("Cannot read MD3: " + path.string());
  const auto &b = bytes_;
  if (str(b, 0, 4, b.size()) != "IDP3" || u32(b, 4, b.size()) != 15)
    throw std::runtime_error("Invalid MD3 header");
  const uint32_t nf = u32(b, 76, b.size()), nt = u32(b, 80, b.size()),
                 ns = u32(b, 84, b.size());
  const uint32_t of = u32(b, 92, b.size()), ot = u32(b, 96, b.size()),
                 os = u32(b, 100, b.size()), end = u32(b, 104, b.size());
  if (!nf || nf > 1024 || nt > 256 || !ns || ns > 256 || end < 108 ||
      end != b.size())
    throw std::runtime_error("Invalid MD3 counts or size");
  if (os > end)
    throw std::runtime_error("Invalid MD3 surface offset");
  layout(end,
         {{of, size_t(nf) * 56}, {ot, size_t(nf) * nt * 112}, {os, end - os}});
  frames_.reserve(nf);
  tags_.resize(nf);
  for (uint32_t f = 0; f < nf; ++f) {
    std::size_t p = of + std::size_t(f) * 56;
    Vec3 a = point(b, p, end), z = point(b, p + 12, end);
    Frame frame{};
    for (int k = 0; k < 3; ++k) {
      frame.minimum[k] = std::min(a[k], z[k]);
      frame.maximum[k] = std::max(a[k], z[k]);
    }
    frame.origin = point(b, p + 24, end);
    frame.radius = f32(b, p + 36, end) / 32.f;
    if (frame.radius < 0)
      throw std::runtime_error("Invalid MD3 radius");
    frame.name = str(b, p + 40, 16, end);
    frames_.push_back(frame);
    for (uint32_t t = 0; t < nt; ++t) {
      p = ot + (std::size_t(f) * nt + t) * 112;
      Tag tag{};
      tag.name = str(b, p, 64, end);
      tag.origin = point(b, p + 64, end);
      for (int j = 0; j < 3; ++j)
        tag.axes[j] = direction({f32(b, p + 76 + j * 12, end),
                                 f32(b, p + 80 + j * 12, end),
                                 f32(b, p + 84 + j * 12, end)});
      tags_[f].push_back(tag);
    }
  }
  std::size_t base = os;
  surfaces_.reserve(ns);
  for (uint32_t s = 0; s < ns; ++s) {
    span(b, base, 108, end);
    if (str(b, base, 4, end) != "IDP3")
      throw std::runtime_error("Invalid MD3 surface");
    uint32_t sf = u32(b, base + 72, end), sh = u32(b, base + 76, end),
             nv = u32(b, base + 80, end), ni = u32(b, base + 84, end);
    uint32_t it = u32(b, base + 88, end), is = u32(b, base + 92, end),
             iu = u32(b, base + 96, end), ix = u32(b, base + 100, end),
             sz = u32(b, base + 104, end);
    if (sf != nf || sh > 256 || !nv || nv > 65535 || !ni || ni > 1000000 ||
        sz < 108)
      throw std::runtime_error("Invalid MD3 surface counts");
    span(b, base, sz, end);
    std::size_t limit = base + sz;
    layout(sz, {{it, size_t(ni) * 12},
                {is, size_t(sh) * 68},
                {iu, size_t(nv) * 8},
                {ix, size_t(sf) * nv * 8}});
    Surface surface{};
    surface.name = str(b, base + 4, 64, limit);
    surface.xyzOffset = base + ix;
    for (uint32_t j = 0; j < sh; ++j)
      surface.shaders.push_back(
          str(b, base + is + std::size_t(j) * 68, 64, limit));
    for (uint32_t j = 0; j < nv; ++j)
      surface.uv.push_back({f32(b, base + iu + std::size_t(j) * 8, limit),
                            f32(b, base + iu + std::size_t(j) * 8 + 4, limit)});
    for (uint32_t j = 0; j < ni; ++j) {
      std::size_t p = base + it + std::size_t(j) * 12;
      auto a = u32(b, p, limit), c = u32(b, p + 4, limit),
           d = u32(b, p + 8, limit);
      if (a >= nv || c >= nv || d >= nv)
        throw std::runtime_error("Invalid MD3 triangle index");
      surface.triangles.push_back({d, c, a});
    }
    surfaces_.push_back(std::move(surface));
    base = limit;
  }
  if (base != end)
    throw std::runtime_error("Invalid MD3 surface end");
}
const std::vector<Tag> &Model::tags(std::size_t frame) const {
  return tags_.at(frame);
}
Pose Model::sample(std::size_t surface, float frame) const {
  if (!std::isfinite(frame))
    throw std::invalid_argument("Invalid MD3 frame");
  const auto &s = surfaces_.at(surface);
  const float at = std::clamp(frame, 0.f, float(frameCount() - 1));
  const auto a = std::size_t(at), b = std::min(a + 1, frameCount() - 1);
  const float t = at - float(a);
  Pose out;
  out.positions.reserve(s.uv.size());
  out.normals.reserve(s.uv.size());
  auto vertex = [&](std::size_t f, std::size_t i) {
    std::size_t p = s.xyzOffset + (f * s.uv.size() + i) * 8;
    Vec3 v = direction({i16(bytes_, p, bytes_.size()) / 2048.f,
                        i16(bytes_, p + 2, bytes_.size()) / 2048.f,
                        i16(bytes_, p + 4, bytes_.size()) / 2048.f});
    const unsigned lat = bytes_[p + 7], lng = bytes_[p + 6];
    Vec3 n = direction(
        {sine(lat + 64) * sine(lng), sine(lat) * sine(lng), sine(lng + 64)});
    return std::pair{v, n};
  };
  for (std::size_t i = 0; i < s.uv.size(); ++i) {
    auto [p, n] = vertex(a, i);
    if (t == 0) {
      out.positions.push_back(p);
      out.normals.push_back(n);
      continue;
    }
    auto [q, m] = vertex(b, i);
    Vec3 v{}, z{};
    float len = 0;
    for (int k = 0; k < 3; ++k) {
      v[k] = p[k] + (q[k] - p[k]) * t;
      z[k] = n[k] + (m[k] - n[k]) * t;
      len += z[k] * z[k];
    }
    if (len > 1e-12f) {
      len = std::sqrt(len);
      for (auto &x : z)
        x /= len;
    } else
      z = n;
    out.positions.push_back(v);
    out.normals.push_back(z);
  }
  return out;
}
} // namespace vesper::md3
