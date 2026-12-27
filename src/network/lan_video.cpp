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

#include "network/lan_video.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <utility>

#include "math/size.hpp"
#include "util/gettext.hpp"
#include "util/log.hpp"
#include "video/drawing_context.hpp"
#include "video/sdl_surface.hpp"
#include "video/sdl_surface_ptr.hpp"
#include "video/surface.hpp"
#include "video/video_system.hpp"

namespace lan {

namespace {

constexpr int s_max_width = 960;
constexpr int s_max_height = 600;
constexpr size_t s_max_jpeg_size = 512 * 1024;
constexpr auto s_frame_period = std::chrono::milliseconds(33);
constexpr int s_jpeg_quality = 66;

int
read_be16(const std::vector<uint8_t>& frame, size_t offset)
{
  return (frame[offset] << 8) | frame[offset + 1];
}

Size
jpeg_size(const std::vector<uint8_t>& frame)
{
  if (frame.size() < 4 || frame.size() > s_max_jpeg_size ||
      read_be16(frame, 0) != 0xffd8 || read_be16(frame, frame.size() - 2) != 0xffd9)
    return {};

  Size size;
  size_t offset = 2;
  while (offset + 4 <= frame.size())
  {
    if (frame[offset++] != 0xff)
      return {};

    while (offset < frame.size() && frame[offset] == 0xff)
      ++offset;

    if (offset + 2 >= frame.size())
      return {};

    const uint8_t marker = frame[offset++];
    const size_t length = static_cast<size_t>(read_be16(frame, offset));
    if (length < 2 || length > frame.size() - offset)
      return {};

    // Only decode bounded baseline, three-component frames as emitted by
    // the sender. Reject oversized headers before asking SDL_image to allocate.
    switch (marker)
    {
      case 0xc0: // Start of frame
        if (length != 17 || size.width != 0 || frame[offset + 2] != 8 || frame[offset + 7] != 3)
          return {};
        size = Size(read_be16(frame, offset + 5), read_be16(frame, offset + 3));
        if (size.width < 1 || size.width > s_max_width || size.height < 1 || size.height > s_max_height)
          return {};
        break;
      case 0xda: // Start of scan
        return size;
      case 0xc4: // Huffman table
      case 0xdb: // Quantization table
      case 0xdd: // Restart interval
      case 0xe0: // JFIF
      case 0xee: // Adobe color transform
      case 0xfe: // Comment
        break;
      default:
        return {};
    }
    offset += length;
  }
  return {};
}

using IOStreamPtr = std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)>;

std::vector<uint8_t>
encode(SDL_Surface& screenshot)
{
  if (screenshot.w < 1 || screenshot.h < 1)
    return {};

  const double scale = std::min({1.0, s_max_width / static_cast<double>(screenshot.w),
                                       s_max_height / static_cast<double>(screenshot.h)});
  const int width = std::max(1, static_cast<int>(screenshot.w * scale));
  const int height = std::max(1, static_cast<int>(screenshot.h * scale));
  SDLSurfacePtr scaled;
  SDL_Surface* image = &screenshot;
  if (width != screenshot.w || height != screenshot.h)
  {
    SDL_SetSurfaceBlendMode(image, SDL_BLENDMODE_NONE);
    scaled.reset(SDL_ScaleSurface(image, width, height, SDL_SCALEMODE_LINEAR));
    if (!scaled)
      return {};
    image = scaled.get();
  }

  IOStreamPtr stream(SDL_IOFromDynamicMem(), &SDL_CloseIO);
  if (!stream || !SDLSurface::save_jpg(*image, *stream, s_jpeg_quality))
    return {};

  const Sint64 size = SDL_TellIO(stream.get());
  if (size <= 0 || size > static_cast<Sint64>(s_max_jpeg_size))
    return {};

  const auto* bytes = static_cast<const uint8_t*>(
    SDL_GetPointerProperty(SDL_GetIOProperties(stream.get()), SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, nullptr));
  if (!bytes)
    return {};
  return std::vector<uint8_t>(bytes, bytes + size);
}

SDLSurfacePtr
decode(const std::vector<uint8_t>& frame)
{
  const Size size = jpeg_size(frame);
  if (size.width < 1 || size.height < 1)
    return {};

  IOStreamPtr stream(SDL_IOFromConstMem(frame.data(), frame.size()), &SDL_CloseIO);
  if (!stream)
    return {};

  auto surface = SDLSurface::load_jpg(*stream);
  if (!surface || surface->w != size.width || surface->h != size.height)
    return {};
  return surface;
}

} // namespace

class Video::Encoder final
{
private:
  class Mutex final
  {
  public:
    Mutex() :
      m_handle(SDL_CreateMutex(), &SDL_DestroyMutex)
    {
      if (!m_handle)
        throw std::runtime_error(SDL_GetError());
    }

    void lock() { SDL_LockMutex(m_handle.get()); }
    void unlock() { SDL_UnlockMutex(m_handle.get()); }
    SDL_Mutex* get() const { return m_handle.get(); }

  private:
    std::unique_ptr<SDL_Mutex, decltype(&SDL_DestroyMutex)> m_handle;
  };

  struct WaitThread final
  {
    void operator()(SDL_Thread* thread) const { SDL_WaitThread(thread, nullptr); }
  };

public:
  Encoder() :
    m_mutex(),
    m_request(SDL_CreateCondition(), &SDL_DestroyCondition),
    m_stop(false),
    m_busy(false),
    m_capture(),
    m_encoded(),
    m_next_capture(),
    m_thread(nullptr)
  {
    if (!m_request)
      throw std::runtime_error(SDL_GetError());
    m_thread.reset(SDL_CreateThread(&Encoder::run_thread, "LAN video encoder", this));
    if (!m_thread)
      throw std::runtime_error(SDL_GetError());
  }

  ~Encoder()
  {
    {
      const std::lock_guard<Mutex> lock(m_mutex);
      m_stop = true;
    }
    SDL_SignalCondition(m_request.get());
  }

  std::vector<uint8_t> capture(VideoSystem& video_system)
  {
    std::vector<uint8_t> frame;
    bool busy;
    {
      const std::lock_guard<Mutex> lock(m_mutex);
      frame.swap(m_encoded);
      busy = m_busy;
    }

    const auto now = std::chrono::steady_clock::now();
    if (busy || now < m_next_capture)
      return frame;

    m_next_capture = now + s_frame_period;
    auto screenshot = video_system.make_screenshot();
    if (screenshot)
    {
      {
        const std::lock_guard<Mutex> lock(m_mutex);
        m_capture = std::move(screenshot);
        m_busy = true;
      }
      SDL_SignalCondition(m_request.get());
    }
    return frame;
  }

private:
  static int SDLCALL run_thread(void* encoder)
  {
    static_cast<Encoder*>(encoder)->run();
    return 0;
  }

  void run()
  {
    std::unique_lock<Mutex> lock(m_mutex);
    while (true)
    {
      while (!m_stop && !m_busy)
        SDL_WaitCondition(m_request.get(), m_mutex.get());
      if (m_stop)
        return;

      auto screenshot = std::move(m_capture);
      lock.unlock();
      std::vector<uint8_t> frame;
      try
      {
        frame = encode(*screenshot);
      }
      catch (const std::exception&)
      {}
      lock.lock();
      m_encoded = std::move(frame);
      m_busy = false;
    }
  }

private:
  Mutex m_mutex;
  std::unique_ptr<SDL_Condition, decltype(&SDL_DestroyCondition)> m_request;
  bool m_stop;
  bool m_busy;
  SDLSurfacePtr m_capture;
  std::vector<uint8_t> m_encoded;
  std::chrono::steady_clock::time_point m_next_capture;
  std::unique_ptr<SDL_Thread, WaitThread> m_thread;
};

Video::Video() :
  m_encoder(),
  m_frame()
{}

Video::~Video() = default;

void
Video::check_encoder()
{
  SDLSurfacePtr sample(SDL_CreateSurface(8, 8, SDL_PIXELFORMAT_RGB24));
  if (!sample || jpeg_size(encode(*sample)).width == 0)
    throw std::runtime_error(_("LAN video requires JPEG encoding support in SDL_image."));
}

std::vector<uint8_t>
Video::capture(VideoSystem& video_system)
{
  if (!m_encoder)
    m_encoder = std::make_unique<Encoder>();
  return m_encoder->capture(video_system);
}

bool
Video::receive(VideoSystem& video_system, const std::vector<uint8_t>& frame)
{
  try
  {
    auto surface = decode(frame);
    if (surface)
    {
      TexturePtr texture = video_system.new_texture(*surface);
      if (texture)
      {
        m_frame = Surface::from_texture(texture);
        return true;
      }
    }
  }
  catch (const std::exception& e)
  {
    log_warning << "Could not display a LAN frame: " << e.what() << std::endl;
  }
  return false;
}

void
Video::draw(DrawingContext& context) const
{
  if (!m_frame)
    return;

  const float width = static_cast<float>(m_frame->get_width());
  const float height = static_cast<float>(m_frame->get_height());
  const float scale = std::min(context.get_width() / width, context.get_height() / height);
  const Vector offset((context.get_width() - width * scale) / 2.0f,
                      (context.get_height() - height * scale) / 2.0f);
  context.color().draw_surface_scaled(m_frame,
    Rectf(offset, offset + Vector(width * scale, height * scale)), LAYER_LIGHTMAP + 1);
}

void
Video::clear()
{
  m_encoder.reset();
  m_frame.reset();
}

} // namespace lan
