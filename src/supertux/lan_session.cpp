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

#include "supertux/lan_session.hpp"

#include <algorithm>
#include <stdexcept>
#include <string_view>

#include "audio/sound_manager.hpp"
#include "control/input_manager.hpp"
#include "network/lan_video.hpp"
#include "util/gettext.hpp"
#include "video/video_system.hpp"

namespace lan {

namespace {

constexpr std::array<Control, 11> s_gameplay_controls{
  Control::LEFT, Control::RIGHT, Control::UP, Control::DOWN,
  Control::JUMP, Control::ACTION, Control::ITEM,
  Control::PEEK_LEFT, Control::PEEK_RIGHT, Control::PEEK_UP, Control::PEEK_DOWN
};

// Wire IDs identify short gameplay cues already installed on the guest.
constexpr std::array<std::string_view, 20> s_effects{
  "sounds/bigjump.wav", "sounds/brick.wav", "sounds/coin.wav", "sounds/door.wav",
  "sounds/explosion.wav", "sounds/fall.wav", "sounds/fire-flower.wav", "sounds/flip.wav",
  "sounds/grow.wav", "sounds/hurt.wav", "sounds/jump.wav", "sounds/kick.wav",
  "sounds/kill.wav", "sounds/savebell2.wav", "sounds/shoot.wav", "sounds/skid.wav",
  "sounds/splash.wav", "sounds/stomp.wav", "sounds/trampoline.wav", "sounds/warp.wav"
};

void check_video()
{
  if (!VideoSystem::current() || !VideoSystem::current()->get_window())
    throw std::runtime_error(_("LAN co-op needs a graphical window."));
}

} // namespace

void
Session::host(uint16_t port)
{
  check_video();
  if (InputManager::current()->get_num_users() != 1)
    throw std::runtime_error(_("Remove extra local players before hosting LAN co-op."));
  Video::check_encoder();

  m_transport.host(port);
  m_port = port;
}

void
Session::join(const std::string& ipv4, uint16_t port)
{
  check_video();
  m_transport.join(ipv4, port);
  m_port = port;
}

void
Session::stop()
{
  m_transport.stop();
}

void
Session::poll()
{
  m_transport.poll();
}

unsigned
Session::guest_count() const
{
  const auto& guests = m_transport.guests();
  return static_cast<unsigned>(std::count_if(guests.begin(), guests.end(), [](const Guest& guest) {
    return guest.connected;
  }));
}

void
Session::apply_remote_inputs(bool playing)
{
  m_playing = playing;
  for (unsigned slot = 0; slot < max_guests; ++slot)
  {
    auto& controller = m_controllers[slot];
    controller.update();
    const auto& remote = guest(slot);
    const uint16_t pressed = m_transport.consume_pressed(slot);
    const uint16_t buttons = playing && remote.connected ? static_cast<uint16_t>(remote.buttons | pressed) : 0;
    for (unsigned bit = 0; bit < s_gameplay_controls.size(); ++bit)
      controller.set_control(s_gameplay_controls[bit], (buttons & (1u << bit)) != 0);
  }
}

void
Session::send_input(const Controller& controller, bool focused)
{
  uint16_t buttons = 0;
  if (focused)
  {
    for (unsigned bit = 0; bit < s_gameplay_controls.size(); ++bit)
    {
      if (controller.hold(s_gameplay_controls[bit]))
        buttons |= static_cast<uint16_t>(1u << bit);
    }
  }
  m_transport.send_input(buttons);
}

void
Session::record_sound(const std::string& filename)
{
  if (!m_playing || !hosting() || guest_count() == 0)
    return;

  const auto effect = std::find(s_effects.begin(), s_effects.end(), filename);
  if (effect != s_effects.end())
    m_transport.send_sound(static_cast<uint8_t>(effect - s_effects.begin()));
}

void
Session::play_sounds()
{
  for (const uint8_t effect : m_transport.take_sounds())
  {
    if (effect < s_effects.size())
      SoundManager::current()->play(std::string(s_effects[effect]));
  }
}

Session&
session()
{
  static Session instance;
  return instance;
}

} // namespace lan
