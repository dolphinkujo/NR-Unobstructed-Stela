#pragma once

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace stela {

struct ModConfig {
    // [general]
    bool enabled = true;
    bool auto_reload = true;

    // [physics]
    bool side_pass_through = true;
    bool airborne_outside_wall_jump = true;
    bool top_two_way_solid = true;
    float top_normal_threshold = 0.70f;
    float top_min_height = 2.20f;
    float outside_plane_margin = 0.15f;
    float wall_jump_min_air_time = 0.02f;

    // [combat]
    bool friendly_bullet_pass_through = true;
    bool friendly_melee_no_backlash = true;
    bool friendly_melee_ignore_cover = true;

    // [camera]
    bool ignore_camera_collision = true;
    bool ignore_lock_on_los = true;

    // [visual]
    bool semi_transparent = true;
    float normal_alpha = 0.40f;
    float inside_alpha = 0.16f;
    float inside_radius = 2.35f;
    float inside_height = 2.40f;

    // [debug]
    bool log_enabled = true;
    bool verbose_log = false;
};

namespace cfg_util {

inline std::string Trim(std::string s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

inline std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline bool ParseBool(const std::string& v, bool fallback) {
    std::string lo = ToLower(Trim(v));
    if (lo == "true" || lo == "1" || lo == "yes" || lo == "on") return true;
    if (lo == "false" || lo == "0" || lo == "no" || lo == "off") return false;
    return fallback;
}

inline float ParseFloat(const std::string& v, float fallback) {
    std::string t = Trim(v);
    if (t.empty()) return fallback;
    char* end = nullptr;
    float res = std::strtof(t.c_str(), &end);
    if (end == t.c_str() || !std::isfinite(res)) return fallback;
    return res;
}

inline void WriteDefaultIni(const std::filesystem::path& path) {
    std::ofstream f(path, std::ios::out | std::ios::trunc);
    if (!f.is_open()) return;
    f << "# ============================================================\n"
      << "# NR Unobstructed Stela Configuration (v0.0.1)\n"
      << "# Hot-reloads automatically (~1s) when auto_reload = true\n"
      << "# ============================================================\n\n"
      << "[general]\n"
      << "enabled = true\n"
      << "auto_reload = true\n\n"
      << "[physics]\n"
      << "# Allow friendly players/allies to walk & roll through sides of friendly Raider stelas\n"
      << "side_pass_through = true\n"
      << "# Keep side collision while airborne outside the stela so wall-jumping to the top still works\n"
      << "airborne_outside_wall_jump = true\n"
      << "# Keep top slab 2-way solid (stand on top cleanly; jumping inside bumps underside)\n"
      << "top_two_way_solid = true\n"
      << "# |normal.y| threshold separating top/bottom faces from side faces (0.50 - 0.90)\n"
      << "top_normal_threshold = 0.70\n"
      << "# Minimum height (meters) above stela base for a contact to count as the top slab\n"
      << "top_min_height = 2.20\n"
      << "# Tolerance (meters) for judging whether an airborne player is outside a side wall plane\n"
      << "outside_plane_margin = 0.15\n"
      << "# Minimum airborne time (seconds) before outer side wall turns solid for wall-jumping\n"
      << "wall_jump_min_air_time = 0.02\n\n"
      << "[combat]\n"
      << "# Friendly spells, incantations, AoW projectiles, bows, and thrown items pass through stela\n"
      << "friendly_bullet_pass_through = true\n"
      << "# Friendly melee swings do not bounce off friendly stelas\n"
      << "friendly_melee_no_backlash = true\n"
      << "# Friendly melee attacks can hit enemies through friendly stelas (bypass isDamageCover)\n"
      << "friendly_melee_ignore_cover = true\n\n"
      << "[camera]\n"
      << "# Camera glides through friendly stelas without snapping inward\n"
      << "ignore_camera_collision = true\n"
      << "# Lock-on line of sight ignores friendly stelas\n"
      << "ignore_lock_on_los = true\n\n"
      << "[visual]\n"
      << "# Render friendly Raider stelas semi-transparent at runtime (no asset file edits)\n"
      << "semi_transparent = true\n"
      << "# Default opacity (0.05 - 1.00)\n"
      << "normal_alpha = 0.40\n"
      << "# Extra-faded opacity when local player is inside the stela (0.05 - 1.00)\n"
      << "inside_alpha = 0.16\n"
      << "# Horizontal radius (meters) from stela center to trigger inside_alpha\n"
      << "inside_radius = 2.35\n"
      << "# Vertical height (meters) from stela base to trigger inside_alpha (keep below top deck ~3.0m)\n"
      << "inside_height = 2.40\n\n"
      << "[debug]\n"
      << "log_enabled = true\n"
      << "verbose_log = false\n";
}

inline bool LoadIni(const std::filesystem::path& path, ModConfig& out) {
    std::ifstream f(path);
    if (!f.is_open()) return false;

    ModConfig cfg{};
    std::string section;
    std::string line;
    while (std::getline(f, line)) {
        // Strip UTF-8 BOM if present on first line
        if (line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }
        // Strip comments (# or ;)
        size_t cpos = line.find_first_of("#;");
        if (cpos != std::string::npos) line.erase(cpos);
        line = Trim(line);
        if (line.empty()) continue;

        if (line.front() == '[' && line.back() == ']') {
            section = ToLower(Trim(line.substr(1, line.size() - 2)));
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = ToLower(Trim(line.substr(0, eq)));
        std::string val = Trim(line.substr(eq + 1));

        if (section == "general") {
            if (key == "enabled") cfg.enabled = ParseBool(val, cfg.enabled);
            else if (key == "auto_reload") cfg.auto_reload = ParseBool(val, cfg.auto_reload);
        } else if (section == "physics") {
            if (key == "side_pass_through") cfg.side_pass_through = ParseBool(val, cfg.side_pass_through);
            else if (key == "airborne_outside_wall_jump") cfg.airborne_outside_wall_jump = ParseBool(val, cfg.airborne_outside_wall_jump);
            else if (key == "top_two_way_solid") cfg.top_two_way_solid = ParseBool(val, cfg.top_two_way_solid);
            else if (key == "top_normal_threshold") cfg.top_normal_threshold = std::clamp(ParseFloat(val, cfg.top_normal_threshold), 0.30f, 0.95f);
            else if (key == "top_min_height") cfg.top_min_height = std::clamp(ParseFloat(val, cfg.top_min_height), 0.50f, 6.00f);
            else if (key == "outside_plane_margin") cfg.outside_plane_margin = std::clamp(ParseFloat(val, cfg.outside_plane_margin), -0.50f, 1.00f);
            else if (key == "wall_jump_min_air_time") cfg.wall_jump_min_air_time = std::clamp(ParseFloat(val, cfg.wall_jump_min_air_time), 0.00f, 0.50f);
        } else if (section == "combat") {
            if (key == "friendly_bullet_pass_through") cfg.friendly_bullet_pass_through = ParseBool(val, cfg.friendly_bullet_pass_through);
            else if (key == "friendly_melee_no_backlash") cfg.friendly_melee_no_backlash = ParseBool(val, cfg.friendly_melee_no_backlash);
            else if (key == "friendly_melee_ignore_cover") cfg.friendly_melee_ignore_cover = ParseBool(val, cfg.friendly_melee_ignore_cover);
        } else if (section == "camera") {
            if (key == "ignore_camera_collision") cfg.ignore_camera_collision = ParseBool(val, cfg.ignore_camera_collision);
            else if (key == "ignore_lock_on_los") cfg.ignore_lock_on_los = ParseBool(val, cfg.ignore_lock_on_los);
        } else if (section == "visual") {
            if (key == "semi_transparent") cfg.semi_transparent = ParseBool(val, cfg.semi_transparent);
            else if (key == "normal_alpha") cfg.normal_alpha = std::clamp(ParseFloat(val, cfg.normal_alpha), 0.05f, 1.00f);
            else if (key == "inside_alpha") cfg.inside_alpha = std::clamp(ParseFloat(val, cfg.inside_alpha), 0.05f, 1.00f);
            else if (key == "inside_radius") cfg.inside_radius = std::clamp(ParseFloat(val, cfg.inside_radius), 0.50f, 8.00f);
            else if (key == "inside_height") cfg.inside_height = std::clamp(ParseFloat(val, cfg.inside_height), 1.00f, 15.00f);
        } else if (section == "debug") {
            if (key == "log_enabled") cfg.log_enabled = ParseBool(val, cfg.log_enabled);
            else if (key == "verbose_log") cfg.verbose_log = ParseBool(val, cfg.verbose_log);
        }
    }

    out = cfg;
    return true;
}

} // namespace cfg_util
} // namespace stela
