#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Vesper asset coordinates are 32 MD3 units per metre. Decoded geometry
// is right-handed Y-up, with -Z forward and counterclockwise front faces.
// Tag axes are the original X/Y/Z basis vectors expressed in that space.
namespace vesper::md3 {
using Vec3 = std::array<float, 3>;
struct Frame {
  Vec3 minimum, maximum, origin;
  float radius;
  std::string name;
};
struct Tag {
  std::string name;
  Vec3 origin;
  std::array<Vec3, 3> axes;
};
struct Surface {
  std::string name;
  std::vector<std::string> shaders;
  std::vector<std::array<float, 2>> uv;
  std::vector<std::array<uint32_t, 3>> triangles;

private:
  std::size_t xyzOffset = 0;
  friend class Model;
};
struct Pose {
  std::vector<Vec3> positions, normals;
};
class Model {
public:
  explicit Model(const std::filesystem::path &path);
  const std::vector<Surface> &surfaces() const noexcept { return surfaces_; }
  const std::vector<Frame> &frames() const noexcept { return frames_; }
  std::size_t frameCount() const noexcept { return frames_.size(); }
  const std::vector<Tag> &tags(std::size_t frame) const;
  // Frame clamped to valid range; normals are decoded, interpolated and
  // normalized.
  Pose sample(std::size_t surface, float frame) const;

private:
  std::vector<uint8_t> bytes_;
  std::vector<Frame> frames_;
  std::vector<std::vector<Tag>> tags_;
  std::vector<Surface> surfaces_;
};
} // namespace vesper::md3
