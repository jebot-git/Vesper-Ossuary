#pragma once

#include <array>
#include <string>
#include <string_view>

namespace vesper::sfx {
inline constexpr std::string_view root = "prototypes/sfx_redesign/";
inline constexpr std::array banks{"combat_weapons", "enemies_and_horror", "foley_and_items", "environments_and_studies"};

inline std::string wav(std::string_view bank, std::string_view cue) {
    std::string path(root);
    return path.append(bank).append("/wav/").append(cue).append(".wav");
}
inline std::string combat(std::string_view cue) { return wav(banks[0], cue); }
inline std::string enemy(std::string_view cue) { return wav(banks[1], cue); }
inline std::string foley(std::string_view cue) { return wav(banks[2], cue); }
inline std::string environment(std::string_view cue) { return wav(banks[3], cue); }

inline constexpr std::string_view cityBedPath = "audio/foley/bed_city_streets.wav";
inline constexpr std::string_view cityArchitecturePath = "audio/foley/arch_city_belfry.wav";
inline std::string cityBed() { return std::string(cityBedPath); }
inline std::string cityArchitecture() { return std::string(cityArchitecturePath); }

struct Study { std::string_view family, bed, architecture; };
inline constexpr std::array studies{
    Study{"01_caisson", "bed_01_caisson", "arch_01_caisson_valve"},
    Study{"02_meridian", "bed_02_meridian", "arch_02_meridian_cable"},
    Study{"03_orchard", "bed_03_orchard", "arch_03_orchard_glass"},
    Study{"04_glaze", "bed_04_glaze", "arch_04_glaze_kiln_crack"},
    Study{"05_velvet", "bed_05_velvet", "arch_05_velvet_pulley"},
    Study{"06_carbon", "bed_06_carbon", "arch_06_carbon_press"},
};
inline const Study& studyForLevel(int level) {
    constexpr std::array districtStudies{4, 3, 3, 2, 0, 1, 1, 5};
    return studies[districtStudies.at(level)];
}
}
