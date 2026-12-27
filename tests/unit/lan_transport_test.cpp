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

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

#include "network/lan_transport.hpp"

namespace {

constexpr char s_localhost[] = "127.0.0.1";
using Clients = std::array<lan::Transport, lan::max_guests + 1>;

template<typename Condition>
void
wait_until(lan::Transport& host, Clients& clients, Condition condition, const char* failure)
{
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  do
  {
    host.poll();
    for (auto& client : clients)
      client.poll();

    if (condition())
      return;

    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  while (std::chrono::steady_clock::now() < deadline);

  throw std::runtime_error(failure);
}

void
require(bool condition, const char* failure)
{
  if (!condition)
    throw std::runtime_error(failure);
}

} // namespace

int main()
{
  try
  {
    lan::Transport host;
    Clients clients{};
    host.host(0);
    const std::uint16_t port = host.host_port();
    require(port != 0, "The OS must assign a port.");

    for (std::size_t slot = 0; slot < lan::max_guests; ++slot)
    {
      auto& client = clients[slot];
      client.join(s_localhost, port);
      wait_until(host, clients, [&client] { return client.connected(); }, "Client could not join.");
      require(client.player_slot() == static_cast<int>(slot) && host.guests()[slot].connected,
              "Host and client disagree on the assigned slot.");
    }

    auto& overflow = clients.back();
    overflow.join(s_localhost, port);
    wait_until(host, clients, [&overflow] { return !overflow.joining(); },
               "The host did not respond to a join request when full.");
    require(!overflow.connected(), "The host admitted too many guests.");

    auto& client = clients.front();
    client.send_input(128);
    client.send_input(0);
    wait_until(host, clients, [&host] { return host.consume_pressed(0) == 128; },
               "A fast tap did not reach the simulation.");
    require(host.consume_pressed(0) == 0 && host.guests()[0].buttons == 0,
            "The fast tap was repeated or left a button pressed.");

    host.send_frame({1});
    host.send_frame({2});
    wait_until(host, clients, [&client] { return client.take_frame() == std::vector<std::uint8_t>{2}; },
               "The newest unsent frame did not replace the previous one.");

    const std::vector<std::uint8_t> large_frame(lan::max_frame_bytes, 42);
    host.send_frame(large_frame);
    wait_until(host, clients, [&client, &large_frame] { return client.take_frame() == large_frame; },
               "A large frame did not survive partial writes and reads.");

    for (std::uint8_t effect = 0; effect < 20; ++effect)
    {
      host.send_sound(effect);
      host.send_sound(effect);
    }

    std::vector<std::uint8_t> sounds;
    wait_until(host, clients, [&client, &sounds]
    {
      sounds = client.take_sounds();
      return !sounds.empty();
    }, "Sound events did not reach the client.");
    require(sounds.size() == 16 && sounds.front() == 0 && sounds.back() == 15,
            "The sound batch did not deduplicate or enforce its queue limit.");

    client.send_input(1);
    wait_until(host, clients, [&host] { return host.guests()[0].buttons == 1; },
               "The held input did not reach the host.");
    const auto generation = host.guests()[0].generation;
    client.stop();
    wait_until(host, clients, [&host] { return !host.guests()[0].connected; },
               "The host did not release a disconnected guest's slot.");
    require(host.guests()[0].buttons == 0 && host.consume_pressed(0) == 0,
            "Input from a disconnected guest remained active.");

    overflow.join(s_localhost, port);
    wait_until(host, clients, [&overflow] { return overflow.connected(); },
               "A new guest could not fill the released slot.");
    require(overflow.player_slot() == 0 && host.guests()[0].generation != generation,
            "The reused slot did not identify a new guest.");

    host.stop();
    wait_until(host, clients, [&overflow] { return !overflow.connected(); },
               "The client did not detect the host leaving.");
    require(overflow.player_slot() == -1, "The client retained a slot after disconnecting.");
  }
  catch (const std::exception& error)
  {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
