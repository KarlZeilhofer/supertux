//  SuperTux
//
//  This program is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.
//
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with this program.  If not, see <http://www.gnu.org/licenses/>.

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "video/surface_ptr.hpp"

class DrawingContext;
class VideoSystem;

namespace lan {

class Video final
{
public:
  static void check_encoder();

public:
  Video();
  ~Video();

  // Capture on the render thread before presenting. A worker encodes each
  // capture, so the latest complete frame may be from an earlier render.
  std::vector<uint8_t> capture(VideoSystem& video_system);
  bool receive(VideoSystem& video_system, const std::vector<uint8_t>& frame);
  inline bool has_frame() const { return static_cast<bool>(m_frame); }
  void draw(DrawingContext& context) const;
  void clear();

private:
  class Encoder;

private:
  std::unique_ptr<Encoder> m_encoder;
  SurfacePtr m_frame;

private:
  Video(const Video&) = delete;
  Video& operator=(const Video&) = delete;
};

} // namespace lan
