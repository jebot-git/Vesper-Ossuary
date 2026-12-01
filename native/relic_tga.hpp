#pragma once
// Decode the uncompressed true-colour TGA skins shipped with the relic set.
// Output rows are top-down, matching the MD3 UV convention and browser loader.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace vesper::vr {
struct RelicImage {
  unsigned width{}, height{};
  std::vector<unsigned char> pixels;
};
inline RelicImage decodeRelicTga(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in)
    throw std::runtime_error("Missing relic skin " + path.string());
  const std::vector<unsigned char> data((std::istreambuf_iterator<char>(in)),
                                        {});
  if (data.size() < 18 || data[1] != 0 || data[2] != 2 ||
      (data[16] != 24 && data[16] != 32))
    throw std::runtime_error("Unsupported relic TGA " + path.string());
  const unsigned w = data[12] | (unsigned(data[13]) << 8),
                 h = data[14] | (unsigned(data[15]) << 8);
  const size_t channels = data[16] / 8, begin = 18 + data[0];
  if (!w || !h || w > 8192 || h > 8192 ||
      begin + size_t(w) * h * channels > data.size())
    throw std::runtime_error("Invalid relic TGA " + path.string());
  RelicImage result{w, h, std::vector<unsigned char>(size_t(w) * h * 4)};
  const bool top = (data[17] & 0x20) != 0, right = (data[17] & 0x10) != 0;
  for (unsigned y = 0; y < h; ++y)
    for (unsigned x = 0; x < w; ++x) {
      const unsigned sy = top ? y : h - 1 - y, sx = right ? w - 1 - x : x;
      const size_t src = begin + (size_t(sy) * w + sx) * channels,
                   dst = (size_t(y) * w + x) * 4;
      result.pixels[dst] = data[src + 2];
      result.pixels[dst + 1] = data[src + 1];
      result.pixels[dst + 2] = data[src];
      result.pixels[dst + 3] = channels == 4 ? data[src + 3] : 255;
    }
  return result;
}
} // namespace vesper::vr
