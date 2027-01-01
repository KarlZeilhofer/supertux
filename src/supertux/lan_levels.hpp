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

#include <algorithm>
#include <array>
#include <string>

namespace lan {

inline constexpr std::array<const char*, 4> level_paths{
  "levels/world1/welcome_antarctica.stl",
  "levels/world1/journey_begins.stl",
  "levels/world1/frosted_fields.stl",
  "levels/bonus1/another_cold_day.stl"
};

// Only explicitly shipped playable tiles can be requested over the network.
inline constexpr std::array<const char*, 27> island_paths{
  "levels/world1/welcome_antarctica.stl",
  "levels/world1/journey_begins.stl",
  "levels/world1/somewhat_smaller_bath.stl",
  "levels/world1/fork_in_the_road.stl",
  "levels/world1/frosted_fields.stl",
  "levels/world1/stone_cold.stl",
  "levels/world1/more_snowballs.stl",
  "levels/world1/bouncy_mountainside.stl",
  "levels/world1/above_arctic_skies.stl",
  "levels/world1/23rd_airborne.stl",
  "levels/world1/night_chill.stl",
  "levels/world1/into_stars.stl",
  "levels/world1/entrance_cave.stl",
  "levels/world1/under_the_ice.stl",
  "levels/world1/living_inside_fridge.stl",
  "levels/world1/or_just_me.stl",
  "levels/world1/deep_dive_chill.stl",
  "levels/world1/ice_in_the_hole.stl",
  "levels/world1/end_of_tunnel.stl",
  "levels/world1/path_in_clouds.stl",
  "levels/world1/slippery_slide.stl",
  "levels/world1/shattered_bridge.stl",
  "levels/world1/antarctic_outpost.stl",
  "levels/world1/castle_of_nolok.stl",
  "levels/world1/yeti_boss.stl",
  "levels/world1/crystal_mine.stl",
  "levels/world1/between_glaciers.stl"
};

inline bool
is_lan_level_path(const std::string& path)
{
  return std::find(island_paths.begin(), island_paths.end(), path) != island_paths.end() ||
         std::find(level_paths.begin(), level_paths.end(), path) != level_paths.end();
}

} // namespace lan
