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

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "control/controller.hpp"
#include "network/lan_transport.hpp"

namespace lan {

class Session final
{
public:
  void host(uint16_t port);
  void join(const std::string& ipv4, uint16_t port);
  void stop();
  void poll();
  void apply_remote_inputs(bool playing);
  void send_input(const Controller& controller, bool focused);
  void record_sound(const std::string& filename);
  void play_sounds();

  inline bool hosting() const { return m_transport.hosting(); }
  inline bool connected() const { return m_transport.connected(); }
  inline bool joining() const { return m_transport.joining(); }
  inline const std::string& error() const { return m_transport.error(); }
  inline uint16_t port() const { return m_port; }
  inline int player_slot() const { return m_transport.player_slot(); }
  unsigned guest_count() const;

  inline void start_discovery(uint16_t port) { m_transport.start_discovery(port); }
  inline void stop_discovery() { m_transport.stop_discovery(); }
  inline const std::vector<std::string>& discovered_hosts() const { return m_transport.discovered_hosts(); }

  inline const Guest& guest(unsigned slot) const { return m_transport.guests()[slot]; }
  inline const Controller& controller(unsigned slot) const { return m_controllers[slot]; }
  inline void send_frame(std::vector<uint8_t> frame) { m_transport.send_frame(std::move(frame)); }
  inline std::vector<uint8_t> take_frame() { return m_transport.take_frame(); }

private:
  Transport m_transport{};
  std::array<Controller, max_guests> m_controllers{};
  uint16_t m_port = default_port;
  bool m_playing = false;
};

Session& session();

} // namespace lan
