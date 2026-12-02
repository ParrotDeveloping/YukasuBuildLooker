// Blok adından renk ve basitleştirilmiş 3D şekil üretir.
#include "blocks.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <unordered_map>

namespace {

struct Col { const char* name; uint32_t rgb; uint32_t top; uint8_t alpha; };

// top == 0 -> rgb ile aynı
const Col COLORS[] = {
    // Toprak / doğal
    {"stone", 0x7D7D7D, 0, 255}, {"cobblestone", 0x7A7A7A, 0, 255}, {"mossy_cobblestone", 0x6E7A5E, 0, 255},
    {"stone_bricks", 0x7A7979, 0, 255}, {"mossy_stone_bricks", 0x737A63, 0, 255}, {"cracked_stone_bricks", 0x767676, 0, 255},
    {"chiseled_stone_bricks", 0x777777, 0, 255}, {"smooth_stone", 0x9E9E9E, 0, 255},
    {"granite", 0x956756, 0, 255}, {"polished_granite", 0x9A6A59, 0, 255},
    {"diorite", 0xBCBCBC, 0, 255}, {"polished_diorite", 0xC0C0C1, 0, 255},
    {"andesite", 0x888888, 0, 255}, {"polished_andesite", 0x848685, 0, 255},
    {"deepslate", 0x505052, 0, 255}, {"cobbled_deepslate", 0x4D4D50, 0, 255}, {"polished_deepslate", 0x48484A, 0, 255},
    {"deepslate_bricks", 0x474747, 0, 255}, {"cracked_deepslate_bricks", 0x434343, 0, 255},
    {"deepslate_tiles", 0x363637, 0, 255}, {"cracked_deepslate_tiles", 0x343434, 0, 255}, {"chiseled_deepslate", 0x363636, 0, 255},
    {"reinforced_deepslate", 0x505453, 0, 255},
    {"tuff", 0x6C6D66, 0, 255}, {"polished_tuff", 0x626A64, 0, 255}, {"tuff_bricks", 0x62675F, 0, 255}, {"chiseled_tuff", 0x5A6058, 0, 255},
    {"chiseled_tuff_bricks", 0x62675F, 0, 255},
    {"calcite", 0xDFE0DC, 0, 255}, {"dripstone_block", 0x866B5C, 0, 255}, {"pointed_dripstone", 0x866B5C, 0, 255},
    {"blackstone", 0x2A2428, 0, 255}, {"polished_blackstone", 0x35303B, 0, 255}, {"polished_blackstone_bricks", 0x302A31, 0, 255},
    {"cracked_polished_blackstone_bricks", 0x2C2629, 0, 255}, {"chiseled_polished_blackstone", 0x35303B, 0, 255},
    {"gilded_blackstone", 0x382B26, 0, 255},
    {"basalt", 0x515156, 0, 255}, {"polished_basalt", 0x636364, 0, 255}, {"smooth_basalt", 0x484848, 0, 255},
    {"netherrack", 0x6F3634, 0, 255}, {"nether_bricks", 0x2C1519, 0, 255}, {"cracked_nether_bricks", 0x281417, 0, 255},
    {"chiseled_nether_bricks", 0x2F171B, 0, 255}, {"red_nether_bricks", 0x450709, 0, 255},
    {"nether_wart_block", 0x730303, 0, 255}, {"warped_wart_block", 0x177879, 0, 255},
    {"crimson_nylium", 0x852020, 0, 255}, {"warped_nylium", 0x2B7265, 0, 255},
    {"soul_sand", 0x513E32, 0, 255}, {"soul_soil", 0x4B3A2F, 0, 255}, {"glowstone", 0xD4B36A, 0, 255},
    {"magma_block", 0x8E3F1F, 0, 255}, {"shroomlight", 0xF09A4E, 0, 255},
    {"end_stone", 0xDBDE9E, 0, 255}, {"end_stone_bricks", 0xDAE0A2, 0, 255},
    {"purpur_block", 0xA97DA9, 0, 255}, {"purpur_pillar", 0xAB81AB, 0, 255}, {"purpur", 0xA97DA9, 0, 255},
    {"obsidian", 0x0F0B19, 0, 255}, {"crying_obsidian", 0x200A3C, 0, 255}, {"bedrock", 0x555555, 0, 255},
    {"sandstone", 0xD8CB9B, 0, 255}, {"smooth_sandstone", 0xD8CA9C, 0, 255}, {"cut_sandstone", 0xD9CE9F, 0, 255},
    {"chiseled_sandstone", 0xD8CB9B, 0, 255},
    {"red_sandstone", 0xBA6521, 0, 255}, {"smooth_red_sandstone", 0xB5621F, 0, 255}, {"cut_red_sandstone", 0xBD6A24, 0, 255},
    {"chiseled_red_sandstone", 0xB7621F, 0, 255},
    {"sand", 0xDBCFA3, 0, 255}, {"red_sand", 0xBE6721, 0, 255}, {"suspicious_sand", 0xD8CB9C, 0, 255},
    {"gravel", 0x837F7E, 0, 255}, {"suspicious_gravel", 0x837F7E, 0, 255},
    {"dirt", 0x866043, 0, 255}, {"coarse_dirt", 0x77553B, 0, 255}, {"rooted_dirt", 0x90674C, 0, 255},
    {"grass_block", 0x866043, 0x7AAE4D, 255}, {"podzol", 0x7A5A27, 0x5B3F18, 255}, {"mycelium", 0x866043, 0x6F6265, 255},
    {"dirt_path", 0x94793F, 0, 255}, {"farmland", 0x8F6640, 0x523A21, 255},
    {"mud", 0x3C393D, 0, 255}, {"packed_mud", 0x8E6B50, 0, 255}, {"mud_bricks", 0x89684F, 0, 255},
    {"clay", 0xA0A6B3, 0, 255}, {"moss_block", 0x596E2D, 0, 255}, {"moss_carpet", 0x596E2D, 0, 255},
    {"pale_moss_block", 0x6B7067, 0, 255}, {"pale_moss_carpet", 0x6B7067, 0, 255},
    {"snow_block", 0xF9FEFE, 0, 255}, {"snow", 0xF9FEFE, 0, 255}, {"powder_snow", 0xF8FDFD, 0, 255},
    {"ice", 0x91B7FD, 0, 170}, {"frosted_ice", 0x8CB4FA, 0, 170}, {"packed_ice", 0x8DB4FA, 0, 255}, {"blue_ice", 0x74A7FD, 0, 255},
    {"water", 0x3F76E4, 0, 150}, {"bubble_column", 0x3F76E4, 0, 150}, {"lava", 0xD45A12, 0, 255},
    // İnşaat
    {"bricks", 0x966153, 0, 255}, {"terracotta", 0x985E43, 0, 255},
    {"prismarine", 0x63A398, 0, 255}, {"prismarine_bricks", 0x63AB9E, 0, 255}, {"dark_prismarine", 0x335B4B, 0, 255},
    {"sea_lantern", 0xACC8BE, 0, 255},
    {"quartz_block", 0xECE6DF, 0, 255}, {"quartz_pillar", 0xEBE6E0, 0, 255}, {"chiseled_quartz_block", 0xE7E2DA, 0, 255},
    {"smooth_quartz", 0xECE6DF, 0, 255}, {"quartz_bricks", 0xEAE5DD, 0, 255}, {"quartz", 0xECE6DF, 0, 255},
    {"iron_block", 0xDCDCDC, 0, 255}, {"gold_block", 0xF6D03D, 0, 255}, {"diamond_block", 0x62EDE4, 0, 255},
    {"emerald_block", 0x2ACB57, 0, 255}, {"lapis_block", 0x1F4396, 0, 255}, {"redstone_block", 0xAF1805, 0, 255},
    {"coal_block", 0x101010, 0, 255}, {"netherite_block", 0x423D3F, 0, 255}, {"amethyst_block", 0x8562C1, 0, 255},
    {"budding_amethyst", 0x84609F, 0, 255}, {"amethyst_cluster", 0xA47FCF, 0, 255},
    {"raw_iron_block", 0xA6876B, 0, 255}, {"raw_gold_block", 0xDDA92E, 0, 255}, {"raw_copper_block", 0x9A6A4F, 0, 255},
    {"glass", 0xC0DCE2, 0, 80}, {"glass_pane", 0xC0DCE2, 0, 90}, {"tinted_glass", 0x2C2630, 0, 200},
    {"hay_block", 0xA68B0C, 0, 255}, {"bone_block", 0xE1DDC9, 0, 255}, {"honeycomb_block", 0xE5941E, 0, 255},
    {"slime_block", 0x6FC05B, 0, 190}, {"honey_block", 0xFBB935, 0, 200}, {"sponge", 0xC3C04A, 0, 255}, {"wet_sponge", 0xABB447, 0, 255},
    {"melon", 0x6F9124, 0, 255}, {"pumpkin", 0xC67618, 0, 255}, {"carved_pumpkin", 0xC67618, 0, 255}, {"jack_o_lantern", 0xE39A2B, 0, 255},
    {"dried_kelp_block", 0x323B26, 0, 255},
    // Kullanılabilir bloklar
    {"bookshelf", 0x6B5133, 0xB8945F, 255}, {"chiseled_bookshelf", 0x6B5133, 0xB8945F, 255},
    {"crafting_table", 0x77583A, 0xA5774B, 255}, {"furnace", 0x6E6E6E, 0, 255}, {"blast_furnace", 0x5B5A5A, 0, 255},
    {"smoker", 0x6B5A47, 0, 255}, {"chest", 0xA2782F, 0, 255}, {"trapped_chest", 0xA2782F, 0, 255}, {"ender_chest", 0x253536, 0, 255},
    {"barrel", 0x86643A, 0, 255}, {"beacon", 0x75DCD7, 0, 220}, {"tnt", 0xDB4130, 0xB8AFA0, 255}, {"note_block", 0x58392A, 0, 255},
    {"jukebox", 0x5B3D2D, 0, 255}, {"redstone_lamp", 0x8C5A30, 0, 255}, {"target", 0xE2AAA4, 0, 255},
    {"lodestone", 0x939599, 0, 255}, {"respawn_anchor", 0x21183F, 0, 255}, {"anvil", 0x444444, 0, 255},
    {"chipped_anvil", 0x444444, 0, 255}, {"damaged_anvil", 0x444444, 0, 255},
    {"enchanting_table", 0x6E1F1F, 0x2C1F2E, 255}, {"cauldron", 0x4A4A4A, 0, 255}, {"water_cauldron", 0x4A4A4A, 0x3F76E4, 255},
    {"lava_cauldron", 0x4A4A4A, 0xD45A12, 255}, {"hopper", 0x4A4A4A, 0, 255},
    {"piston", 0x9A8A6C, 0, 255}, {"sticky_piston", 0x9A8A6C, 0x7FB06A, 255}, {"piston_head", 0x9A8A6C, 0, 255},
    {"observer", 0x626262, 0, 255}, {"dispenser", 0x6E6E6E, 0, 255}, {"dropper", 0x6E6E6E, 0, 255},
    {"crafter", 0x6B6567, 0, 255},
    {"lectern", 0xA5814F, 0, 255}, {"smithing_table", 0x39383F, 0, 255}, {"cartography_table", 0x684F3A, 0, 255},
    {"fletching_table", 0xC5B47E, 0, 255}, {"loom", 0x8E775B, 0, 255}, {"stonecutter", 0x7B7671, 0, 255},
    {"grindstone", 0x8E8E8E, 0, 255}, {"composter", 0x7A5B33, 0, 255}, {"scaffolding", 0xAA8449, 0, 255},
    {"ladder", 0x7E6340, 0, 255}, {"iron_bars", 0x888C8B, 0, 255}, {"chain", 0x3A4150, 0, 255}, {"iron_chain", 0x3A4150, 0, 255},
    {"lantern", 0x6A5B48, 0, 255}, {"soul_lantern", 0x4E6A6C, 0, 255},
    {"torch", 0xFFD866, 0, 255}, {"wall_torch", 0xFFD866, 0, 255}, {"soul_torch", 0x6AD6E0, 0, 255}, {"soul_wall_torch", 0x6AD6E0, 0, 255},
    {"redstone_torch", 0xC81E0A, 0, 255}, {"redstone_wall_torch", 0xC81E0A, 0, 255},
    {"campfire", 0x5A4630, 0, 255}, {"soul_campfire", 0x4A4A50, 0, 255},
    {"end_rod", 0xE8E4D8, 0, 255}, {"lightning_rod", 0xC06B4F, 0, 255}, {"dragon_egg", 0x0C0910, 0, 255},
    {"spawner", 0x1A2A36, 0, 255}, {"trial_spawner", 0x2A3540, 0, 255}, {"vault", 0x3A4048, 0, 255},
    {"conduit", 0x9F8B6E, 0, 255}, {"bell", 0xDDB642, 0, 255}, {"brewing_stand", 0x7A6B4F, 0, 255},
    {"cake", 0xE8DCCB, 0xF2F0EA, 255}, {"flower_pot", 0x7C4536, 0, 255}, {"decorated_pot", 0x8C4F3A, 0, 255},
    {"sculk", 0x0D1E24, 0, 255}, {"sculk_sensor", 0x0F4552, 0, 255}, {"calibrated_sculk_sensor", 0x0F4552, 0, 255},
    {"sculk_catalyst", 0x1E2A2C, 0, 255}, {"sculk_shrieker", 0x1E2A2C, 0, 255}, {"sculk_vein", 0x0D1E24, 0, 255},
    {"ochre_froglight", 0xF5E9B4, 0, 255}, {"verdant_froglight", 0xE5F4E4, 0, 255}, {"pearlescent_froglight", 0xF5EAF0, 0, 255},
    {"cobweb", 0xE0E0E0, 0, 255}, {"rail", 0x7E6E58, 0, 255}, {"powered_rail", 0x9A7A3A, 0, 255},
    {"detector_rail", 0x7E6E58, 0, 255}, {"activator_rail", 0x8A5A50, 0, 255},
    {"redstone_wire", 0x9C0000, 0, 255}, {"repeater", 0xA0A0A0, 0, 255}, {"comparator", 0xA8A2A0, 0, 255},
    {"lever", 0x7E7E7E, 0, 255}, {"tripwire", 0xD0D0D0, 0, 255}, {"tripwire_hook", 0x8A8A8A, 0, 255},
    {"daylight_detector", 0x8A7558, 0, 255}, {"heavy_weighted_pressure_plate", 0xDCDCDC, 0, 255},
    {"light_weighted_pressure_plate", 0xF6D03D, 0, 255},
    {"command_block", 0xB48A6E, 0, 255}, {"chain_command_block", 0x7EA796, 0, 255}, {"repeating_command_block", 0x7A62B4, 0, 255},
    {"structure_block", 0x584A5A, 0, 255}, {"jigsaw", 0x584A5A, 0, 255},
    {"nether_portal", 0x5A0FCF, 0, 170}, {"end_portal", 0x101820, 0, 255}, {"end_gateway", 0x101820, 0, 255},
    {"end_portal_frame", 0x5B7A6A, 0xDBDE9E, 255},
    // Bitkiler
    {"vine", 0x4A7A23, 0, 255}, {"glow_lichen", 0x6F8A7E, 0, 255}, {"sugar_cane", 0x92C15F, 0, 255},
    {"cactus", 0x5C8F2E, 0, 255}, {"bamboo", 0x5E9A18, 0, 255}, {"kelp", 0x58912C, 0, 255}, {"kelp_plant", 0x58912C, 0, 255},
    {"seagrass", 0x3A8A1E, 0, 255}, {"tall_seagrass", 0x3A8A1E, 0, 255}, {"sea_pickle", 0x5A6B2B, 0, 255},
    {"lily_pad", 0x208030, 0, 255}, {"short_grass", 0x6A9F45, 0, 255}, {"grass", 0x6A9F45, 0, 255},
    {"tall_grass", 0x6A9F45, 0, 255}, {"fern", 0x5E9A3A, 0, 255}, {"large_fern", 0x5E9A3A, 0, 255},
    {"dead_bush", 0x7A5A27, 0, 255}, {"bush", 0x5E9A3A, 0, 255}, {"short_dry_grass", 0xB8A060, 0, 255}, {"tall_dry_grass", 0xB8A060, 0, 255},
    {"wheat", 0xDCBB65, 0, 255}, {"carrots", 0x4A9A2B, 0, 255}, {"potatoes", 0x6B9A2B, 0, 255}, {"beetroots", 0x5A8A2B, 0, 255},
    {"sweet_berry_bush", 0x3A6A3A, 0, 255}, {"nether_wart", 0x8E1C1F, 0, 255}, {"cocoa", 0x8A5A2A, 0, 255},
    {"pumpkin_stem", 0x7A9A3A, 0, 255}, {"melon_stem", 0x7A9A3A, 0, 255}, {"attached_pumpkin_stem", 0x7A9A3A, 0, 255},
    {"attached_melon_stem", 0x7A9A3A, 0, 255}, {"torchflower", 0xD08A30, 0, 255}, {"pitcher_plant", 0x5A8AB0, 0, 255},
    {"poppy", 0xED302C, 0, 255}, {"dandelion", 0xF2E838, 0, 255}, {"blue_orchid", 0x2AABFD, 0, 255}, {"allium", 0xB864E7, 0, 255},
    {"azure_bluet", 0xE3E9EC, 0, 255}, {"red_tulip", 0xD5312A, 0, 255}, {"orange_tulip", 0xEF7E23, 0, 255},
    {"white_tulip", 0xF0F0F0, 0, 255}, {"pink_tulip", 0xEDB4E6, 0, 255}, {"oxeye_daisy", 0xE7E8C9, 0, 255},
    {"cornflower", 0x4762C6, 0, 255}, {"lily_of_the_valley", 0xF1F1F1, 0, 255}, {"wither_rose", 0x2A2F12, 0, 255},
    {"sunflower", 0xF2CE23, 0, 255}, {"lilac", 0xD49CD4, 0, 255}, {"rose_bush", 0xC7302A, 0, 255}, {"peony", 0xE3B9F0, 0, 255},
    {"pink_petals", 0xF2A8C8, 0, 255}, {"spore_blossom", 0xD86CA0, 0, 255}, {"eyeblossom", 0x8A8A80, 0, 255},
    {"brown_mushroom", 0x957051, 0, 255}, {"red_mushroom", 0xC82E2D, 0, 255},
    {"red_mushroom_block", 0xC82E2D, 0, 255}, {"brown_mushroom_block", 0x957051, 0, 255}, {"mushroom_stem", 0xCBC4B9, 0, 255},
    {"crimson_fungus", 0xA02020, 0, 255}, {"warped_fungus", 0x14A08A, 0, 255}, {"crimson_roots", 0x8A1A30, 0, 255},
    {"warped_roots", 0x14907A, 0, 255}, {"nether_sprouts", 0x14907A, 0, 255}, {"weeping_vines", 0x8A1A20, 0, 255},
    {"twisting_vines", 0x14907A, 0, 255}, {"chorus_plant", 0x5D395D, 0, 255}, {"chorus_flower", 0x8E6A8E, 0, 255},
    {"azalea", 0x5B7A2F, 0, 255}, {"flowering_azalea", 0x6E7A3F, 0, 255}, {"big_dripleaf", 0x5A9A2A, 0, 255},
    {"small_dripleaf", 0x5A9A2A, 0, 255}, {"hanging_roots", 0x90674C, 0, 255}, {"mangrove_roots", 0x4A3B2A, 0, 255},
    {"muddy_mangrove_roots", 0x463C33, 0, 255}, {"cave_vines", 0x5A7A2A, 0, 255}, {"cave_vines_plant", 0x5A7A2A, 0, 255},
    {"fire", 0xE8901E, 0, 255}, {"soul_fire", 0x30C8D0, 0, 255},
    {"tube_coral_block", 0x3157D0, 0, 255}, {"brain_coral_block", 0xCF5B9F, 0, 255}, {"bubble_coral_block", 0xA118A0, 0, 255},
    {"fire_coral_block", 0xA3232E, 0, 255}, {"horn_coral_block", 0xD8C944, 0, 255},
    {"heavy_core", 0x50545A, 0, 255}, {"copper_grate", 0xC06B4F, 0, 255}, {"resin_block", 0xD9661C, 0, 255},
    {"resin_bricks", 0xC9591A, 0, 255}, {"creaking_heart", 0x5A4A40, 0, 255},
};

// Ahşap türleri: kalas, kabuk, soyulmuş, yaprak
struct Wood { const char* name; uint32_t planks, bark, stripped, leaves; };
const Wood WOODS[] = {
    {"pale_oak", 0xE8DED8, 0x4A4441, 0xEEE4DE, 0xA0A69A},
    {"dark_oak", 0x4F3218, 0x3C2E1A, 0x4B3420, 0x3A6B1A},
    {"oak", 0xB8945F, 0x6D5533, 0xB29157, 0x4A8F28},
    {"spruce", 0x7A5A34, 0x3A2611, 0x75593A, 0x3D5E3D},
    {"birch", 0xD7C185, 0xD8D7D2, 0xC4B07B, 0x5F8A3A},
    {"jungle", 0xB88764, 0x584419, 0xAB8556, 0x3E8C1A},
    {"acacia", 0xBA6337, 0x676157, 0xAE5D3B, 0x4B7A1E},
    {"mangrove", 0x773636, 0x544229, 0x77373A, 0x4E8A2A},
    {"cherry", 0xE3B3AD, 0x37202A, 0xD79994, 0xF0B5D0},
    {"bamboo", 0xD2BB5C, 0x7E8A2C, 0xC1AE4F, 0x5E9A18},
    {"crimson", 0x6A344B, 0x5C1A1E, 0x89394F, 0x730303},
    {"warped", 0x2B6963, 0x3A3A4D, 0x3A9792, 0x177879},
    {"azalea", 0xB8945F, 0x6D5533, 0xB29157, 0x5B7A2F},
};

const char* const DYES[16] = {"light_blue", "light_gray", "white", "orange", "magenta", "yellow", "lime", "pink",
                              "gray", "cyan", "purple", "blue", "brown", "green", "red", "black"};
// DYES sırasına göre
const uint32_t WOOL[16] = {0x3AAFD9, 0x8E8E86, 0xE9ECEC, 0xF07613, 0xBD44B3, 0xF8C527, 0x70B919, 0xED8DAC,
                           0x3E4447, 0x158991, 0x792AAC, 0x35399D, 0x724728, 0x546D1B, 0xA12722, 0x141519};
const uint32_t CONCRETE[16] = {0x2389C6, 0x7D7D73, 0xCFD5D6, 0xE06100, 0xA9309F, 0xF0AF15, 0x5EA818, 0xD5658E,
                               0x36393D, 0x157788, 0x64209C, 0x2C2E8F, 0x603B1F, 0x495B24, 0x8E2020, 0x080A0F};
const uint32_t TERRACOTTA[16] = {0x716C89, 0x876B62, 0xD1B2A1, 0xA15325, 0x95586C, 0xBA8523, 0x677534, 0xA14E4E,
                                 0x392A23, 0x575B5B, 0x764656, 0x4A3B5B, 0x4D3323, 0x4C532A, 0x8F3D2E, 0x251610};

std::unordered_map<std::string, const Col*>& colorMap() {
    static std::unordered_map<std::string, const Col*> m = [] {
        std::unordered_map<std::string, const Col*> r;
        for (const Col& c : COLORS) r.emplace(c.name, &c);
        return r;
    }();
    return m;
}

bool startsWith(const std::string& s, const char* p) { return s.compare(0, strlen(p), p) == 0; }
bool endsWith(const std::string& s, const char* p) {
    size_t n = strlen(p);
    return s.size() >= n && s.compare(s.size() - n, n, p) == 0;
}
bool has(const std::string& s, const char* p) { return s.find(p) != std::string::npos; }

uint32_t mix(uint32_t a, uint32_t b, float t) {
    auto ch = [&](int sh) {
        float x = ((a >> sh) & 255) * (1 - t) + ((b >> sh) & 255) * t;
        return (uint32_t)(x + 0.5f) << sh;
    };
    return ch(16) | ch(8) | ch(0);
}

uint32_t hashColor(const std::string& s) {
    uint32_t h = 2166136261u;
    for (char c : s) { h ^= (uint8_t)c; h *= 16777619u; }
    // Soluk, doğal tonlar
    uint32_t r = 70 + (h & 0x7F), g = 70 + ((h >> 8) & 0x7F), b = 70 + ((h >> 16) & 0x7F);
    return (r << 16) | (g << 8) | b;
}

struct ColorResult { uint32_t rgb, top; uint8_t alpha; };

bool lookupExact(const std::string& n, ColorResult& out) {
    auto& m = colorMap();
    auto it = m.find(n);
    if (it == m.end()) return false;
    out.rgb = it->second->rgb;
    out.top = it->second->top ? it->second->top : it->second->rgb;
    out.alpha = it->second->alpha;
    return true;
}

bool lookupVariants(const std::string& b, ColorResult& out) {
    if (b.empty()) return false;
    return lookupExact(b, out) || lookupExact(b + "s", out) || lookupExact(b + "_block", out) ||
           lookupExact(b + "_planks", out);
}

ColorResult resolveColor(const std::string& nameIn) {
    ColorResult r{0x808080, 0x808080, 255};
    std::string n = nameIn;
    if (lookupExact(n, r)) return r;

    for (const char* pre : {"waxed_", "infested_", "potted_"})
        if (startsWith(n, pre)) {
            n = n.substr(strlen(pre));
            if (lookupExact(n, r)) return r;
        }

    // Boya renkli bloklar
    for (int i = 0; i < 16; i++) {
        std::string d = std::string(DYES[i]) + "_";
        if (!startsWith(n, d.c_str())) continue;
        std::string rest = n.substr(d.size());
        uint32_t c = WOOL[i];
        uint8_t a = 255;
        if (startsWith(rest, "concrete_powder")) c = mix(CONCRETE[i], 0xFFFFFF, 0.15f);
        else if (startsWith(rest, "concrete")) c = CONCRETE[i];
        else if (startsWith(rest, "glazed_terracotta")) c = mix(CONCRETE[i], 0xFFFFFF, 0.1f);
        else if (startsWith(rest, "terracotta")) c = TERRACOTTA[i];
        else if (startsWith(rest, "stained_glass")) { c = WOOL[i]; a = 120; }
        else if (startsWith(rest, "shulker_box")) c = CONCRETE[i];
        else if (startsWith(rest, "candle")) c = WOOL[i];
        else if (startsWith(rest, "wool") || startsWith(rest, "carpet") || startsWith(rest, "bed") ||
                 startsWith(rest, "banner") || startsWith(rest, "wall_banner")) c = WOOL[i];
        else break;
        r.rgb = r.top = c;
        r.alpha = a;
        return r;
    }

    // Ahşap
    for (const Wood& w : WOODS) {
        std::string pre = std::string(w.name) + "_";
        std::string mid = "_" + pre;
        if (!(startsWith(n, pre.c_str()) || has(n, mid.c_str()))) continue;
        uint32_t c = w.planks;
        if (has(n, "leaves")) c = w.leaves;
        else if (has(n, "sapling") || has(n, "propagule")) c = w.leaves;
        else if (has(n, "_log") || has(n, "_wood") || has(n, "_stem") || has(n, "_hyphae") || n == "bamboo_block" ||
                 n == "stripped_bamboo_block")
            c = has(n, "stripped") ? w.stripped : w.bark;
        r.rgb = r.top = c;
        // Dik kütüklerde üst yüz kalas rengi (kesit)
        if ((has(n, "_log") || has(n, "_stem")) && !has(n, "stripped")) r.top = w.stripped;
        return r;
    }

    // Bakır
    if (has(n, "copper")) {
        uint32_t c = 0xC06B4F;
        if (has(n, "oxidized")) c = 0x52A385;
        else if (has(n, "weathered")) c = 0x6C996E;
        else if (has(n, "exposed")) c = 0xA17E68;
        if (has(n, "copper_ore")) c = mix(has(n, "deepslate") ? 0x505052 : 0x7D7D7D, c, 0.3f);
        r.rgb = r.top = c;
        if (has(n, "bulb")) r.rgb = r.top = mix(c, 0xFFD080, 0.3f);
        return r;
    }

    // Cevherler
    if (endsWith(n, "_ore")) {
        uint32_t base = startsWith(n, "deepslate_") ? 0x505052 : startsWith(n, "nether_") ? 0x6F3634 : 0x7D7D7D;
        uint32_t ore = 0x303030;
        if (has(n, "iron")) ore = 0xD8AF93;
        else if (has(n, "gold")) ore = 0xFCEE4B;
        else if (has(n, "diamond")) ore = 0x5DECF5;
        else if (has(n, "emerald")) ore = 0x17DD62;
        else if (has(n, "lapis")) ore = 0x1F4396;
        else if (has(n, "redstone")) ore = 0xAA0F0F;
        else if (has(n, "quartz")) ore = 0xE8E0D5;
        else if (has(n, "coal")) ore = 0x202020;
        r.rgb = r.top = mix(base, ore, 0.3f);
        return r;
    }

    // Mercanlar
    if (has(n, "coral")) {
        uint32_t c = 0x857C78;
        if (!startsWith(n, "dead_")) {
            if (has(n, "tube")) c = 0x3157D0;
            else if (has(n, "brain")) c = 0xCF5B9F;
            else if (has(n, "bubble")) c = 0xA118A0;
            else if (has(n, "fire")) c = 0xA3232E;
            else if (has(n, "horn")) c = 0xD8C944;
        }
        r.rgb = r.top = c;
        return r;
    }

    // Kafalar
    if (endsWith(n, "_head") || endsWith(n, "_skull")) {
        uint32_t c = 0xC8C8B8;
        if (has(n, "wither")) c = 0x2A2A2A;
        else if (has(n, "zombie")) c = 0x4A8A3A;
        else if (has(n, "creeper")) c = 0x5AB04A;
        else if (has(n, "player")) c = 0x9A6A4A;
        else if (has(n, "dragon")) c = 0x1A1A1A;
        else if (has(n, "piglin")) c = 0xE09A8A;
        r.rgb = r.top = c;
        return r;
    }

    // Son ek / ön ek kırparak tekrar dene
    static const char* SUFFIXES[] = {"_wall_hanging_sign", "_hanging_sign", "_wall_sign", "_sign", "_stairs", "_slab",
                                     "_fence_gate", "_fence", "_wall", "_button", "_pressure_plate", "_trapdoor",
                                     "_door", "_pane", "_carpet", "_wall_banner", "_banner", "_bed", "_wall_fan",
                                     "_fan", "_candle", "_cake"};
    for (const char* suf : SUFFIXES)
        if (endsWith(n, suf)) {
            std::string b = n.substr(0, n.size() - strlen(suf));
            if (lookupVariants(b, r)) return r;
            for (const char* pre : {"smooth_", "polished_", "cut_", "chiseled_", "cracked_", "mossy_"})
                if (startsWith(b, pre) && lookupVariants(b.substr(strlen(pre)), r)) return r;
        }
    for (const char* pre : {"smooth_", "polished_", "cut_", "chiseled_", "cracked_", "mossy_", "stripped_"})
        if (startsWith(n, pre) && lookupVariants(n.substr(strlen(pre)), r)) return r;
    if (lookupVariants(n, r)) return r;

    // Anahtar kelimeler
    if (has(n, "glass")) { r.rgb = r.top = 0xC0DCE2; r.alpha = 90; return r; }
    if (has(n, "leaves")) { r.rgb = r.top = 0x4A8F28; return r; }
    if (has(n, "shulker_box")) { r.rgb = r.top = 0x8B5E8B; return r; }
    if (has(n, "candle")) { r.rgb = r.top = 0xE3D2AA; return r; }
    if (has(n, "bed")) { r.rgb = r.top = 0xA12722; return r; }
    if (has(n, "banner")) { r.rgb = r.top = 0xE9ECEC; return r; }
    if (has(n, "brick")) { r.rgb = r.top = 0x966153; return r; }
    if (has(n, "stone")) { r.rgb = r.top = 0x7D7D7D; return r; }
    if (has(n, "sandstone")) { r.rgb = r.top = 0xD8CB9B; return r; }
    if (has(n, "quartz")) { r.rgb = r.top = 0xECE6DF; return r; }
    if (has(n, "iron")) { r.rgb = r.top = 0xDCDCDC; return r; }

    r.rgb = r.top = hashColor(n);
    return r;
}

// ---------------------------------------------------------------- Şekiller
using Props = std::map<std::string, std::string>;

Box B(int x0, int y0, int z0, int x1, int y1, int z1) {
    return Box{(uint8_t)x0, (uint8_t)y0, (uint8_t)z0, (uint8_t)x1, (uint8_t)y1, (uint8_t)z1};
}

// "north" yönüne göre tanımlı kutuyu verilen yöne döndürür (yukarıdan bakınca saat yönü)
Box rot(Box b, const std::string& facing) {
    int r = 0;
    if (facing == "east") r = 1;
    else if (facing == "south") r = 2;
    else if (facing == "west") r = 3;
    for (int i = 0; i < r; i++) {
        // (x,z) -> (16 - z, x)
        Box n;
        n.x0 = (uint8_t)(16 - b.z1); n.x1 = (uint8_t)(16 - b.z0);
        n.z0 = b.x0; n.z1 = b.x1;
        n.y0 = b.y0; n.y1 = b.y1;
        b = n;
    }
    return b;
}

std::string prop(const Props& p, const char* k, const char* def = "") {
    auto it = p.find(k);
    return it == p.end() ? std::string(def) : it->second;
}

bool connected(const Props& p, const char* dir) {
    std::string v = prop(p, dir);
    return v == "true" || v == "low" || v == "tall";
}

bool isPlant(const std::string& n) {
    static const char* PLANTS[] = {
        "short_grass", "grass", "tall_grass", "fern", "large_fern", "dead_bush", "bush", "short_dry_grass", "tall_dry_grass",
        "wheat", "carrots", "potatoes", "beetroots", "sweet_berry_bush", "nether_wart", "pumpkin_stem", "melon_stem",
        "attached_pumpkin_stem", "attached_melon_stem", "torchflower", "torchflower_crop", "pitcher_plant", "pitcher_crop",
        "poppy", "dandelion", "blue_orchid", "allium", "azure_bluet", "red_tulip", "orange_tulip", "white_tulip",
        "pink_tulip", "oxeye_daisy", "cornflower", "lily_of_the_valley", "wither_rose", "sunflower", "lilac", "rose_bush",
        "peony", "brown_mushroom", "red_mushroom", "crimson_fungus", "warped_fungus", "crimson_roots", "warped_roots",
        "nether_sprouts", "weeping_vines", "weeping_vines_plant", "twisting_vines", "twisting_vines_plant", "sugar_cane",
        "kelp", "kelp_plant", "seagrass", "tall_seagrass", "cobweb", "fire", "soul_fire", "hanging_roots", "cave_vines",
        "cave_vines_plant", "small_dripleaf", "spore_blossom", "open_eyeblossom", "closed_eyeblossom", "firefly_bush",
        "glow_berries", "mangrove_propagule", "pale_hanging_moss", "cactus_flower", "wildflowers", "leaf_litter"};
    for (const char* p : PLANTS)
        if (n == p) return true;
    return endsWith(n, "_sapling") || endsWith(n, "_coral") || endsWith(n, "_coral_fan") || endsWith(n, "_coral_wall_fan");
}

void makeShape(BlockInfo& bi, const std::string& n, const Props& p) {
    auto& bx = bi.boxes;
    auto boxes = [&](std::initializer_list<Box> l) { bi.kind = SH_BOXES; bx.assign(l.begin(), l.end()); };
    std::string facing = prop(p, "facing", "north");

    if (endsWith(n, "_slab")) {
        std::string t = prop(p, "type", "bottom");
        if (t == "double") return;
        boxes({t == "top" ? B(0, 8, 0, 16, 16, 16) : B(0, 0, 0, 16, 8, 16)});
        return;
    }
    if (endsWith(n, "_stairs")) {
        bool top = prop(p, "half", "bottom") == "top";
        Box slab = top ? B(0, 8, 0, 16, 16, 16) : B(0, 0, 0, 16, 8, 16);
        Box step = top ? B(0, 0, 0, 16, 8, 8) : B(0, 8, 0, 16, 16, 8);
        std::string shape = prop(p, "shape", "straight");
        bi.kind = SH_BOXES;
        bx = {slab};
        if (shape == "outer_left") bx.push_back(rot(B(0, step.y0, 0, 8, step.y1, 8), facing));
        else if (shape == "outer_right") bx.push_back(rot(B(8, step.y0, 0, 16, step.y1, 8), facing));
        else {
            bx.push_back(rot(step, facing));
            if (shape == "inner_left") bx.push_back(rot(B(0, step.y0, 8, 8, step.y1, 16), facing));
            else if (shape == "inner_right") bx.push_back(rot(B(8, step.y0, 8, 16, step.y1, 16), facing));
        }
        return;
    }
    if (n == "snow") {
        int layers = atoi(prop(p, "layers", "1").c_str());
        layers = std::max(1, std::min(8, layers));
        if (layers < 8) boxes({B(0, 0, 0, 16, layers * 2, 16)});
        return;
    }
    if (endsWith(n, "_carpet") || endsWith(n, "pressure_plate") || endsWith(n, "rail") || n == "redstone_wire" ||
        n == "tripwire" || n == "lily_pad" || n == "pink_petals" || n == "sculk_vein" || n == "glow_lichen" ||
        n == "resin_clump" || n == "leaf_litter" || n == "wildflowers") {
        boxes({B(0, 0, 0, 16, 1, 16)});
        return;
    }
    if (n == "repeater" || n == "comparator") { boxes({B(0, 0, 0, 16, 2, 16)}); return; }
    if (n == "daylight_detector") { boxes({B(0, 0, 0, 16, 6, 16)}); return; }
    if (n == "farmland" || n == "dirt_path") { boxes({B(0, 0, 0, 16, 15, 16)}); return; }
    if (n == "end_portal_frame") { boxes({B(0, 0, 0, 16, 13, 16)}); return; }
    if (n == "enchanting_table") { boxes({B(0, 0, 0, 16, 12, 16)}); return; }
    if (n == "stonecutter") { boxes({B(0, 0, 0, 16, 9, 16)}); return; }
    if (n == "end_portal") { boxes({B(0, 11, 0, 16, 12, 16)}); return; }
    if (n == "sculk_sensor" || n == "calibrated_sculk_sensor") { boxes({B(0, 0, 0, 16, 8, 16)}); return; }
    if (n == "sculk_shrieker") { boxes({B(0, 0, 0, 16, 8, 16)}); return; }
    if (endsWith(n, "_trapdoor")) {
        if (prop(p, "open") == "true") boxes({rot(B(0, 0, 13, 16, 16, 16), facing)});
        else if (prop(p, "half") == "top") boxes({B(0, 13, 0, 16, 16, 16)});
        else boxes({B(0, 0, 0, 16, 3, 16)});
        return;
    }
    if (endsWith(n, "_door")) {
        if (prop(p, "open") == "true") {
            bool right = prop(p, "hinge") == "right";
            boxes({rot(right ? B(0, 0, 0, 3, 16, 16) : B(13, 0, 0, 16, 16, 16), facing)});
        } else boxes({rot(B(0, 0, 13, 16, 16, 16), facing)});
        return;
    }
    if (endsWith(n, "_fence_gate")) {
        if (prop(p, "open") == "true") boxes({rot(B(0, 5, 7, 2, 16, 16), facing), rot(B(14, 5, 7, 16, 16, 16), facing)});
        else boxes({rot(B(0, 5, 7, 16, 16, 9), facing)});
        return;
    }
    if (endsWith(n, "_fence")) {
        bi.kind = SH_BOXES;
        bx = {B(6, 0, 6, 10, 16, 10)};
        const char* dirs[4] = {"north", "east", "south", "west"};
        for (const char* d : dirs)
            if (connected(p, d)) {
                bx.push_back(rot(B(7, 6, 0, 9, 9, 6), d));
                bx.push_back(rot(B(7, 12, 0, 9, 15, 6), d));
            }
        return;
    }
    if (endsWith(n, "_wall") && !has(n, "_wall_")) {
        bi.kind = SH_BOXES;
        bx = {B(4, 0, 4, 12, 16, 12)};
        const char* dirs[4] = {"north", "east", "south", "west"};
        for (const char* d : dirs)
            if (connected(p, d)) bx.push_back(rot(B(5, 0, 0, 11, prop(p, d) == "tall" ? 16 : 14, 4), d));
        return;
    }
    if (endsWith(n, "_pane") || n == "iron_bars") {
        bi.kind = SH_BOXES;
        bx = {B(7, 0, 7, 9, 16, 9)};
        const char* dirs[4] = {"north", "east", "south", "west"};
        bool any = false;
        for (const char* d : dirs)
            if (connected(p, d)) { bx.push_back(rot(B(7, 0, 0, 9, 16, 7), d)); any = true; }
        if (!any) { bx.push_back(B(0, 0, 7, 16, 16, 9)); }
        return;
    }
    if (n == "ladder") { boxes({rot(B(0, 0, 13, 16, 16, 16), facing)}); return; }
    if (n == "vine") {
        bi.kind = SH_BOXES;
        const char* dirs[4] = {"north", "east", "south", "west"};
        for (const char* d : dirs)
            if (prop(p, d) == "true") bx.push_back(rot(B(0, 0, 0, 16, 16, 1), d));
        if (prop(p, "up") == "true") bx.push_back(B(0, 15, 0, 16, 16, 16));
        if (bx.empty()) bx.push_back(B(0, 0, 0, 16, 16, 1));
        return;
    }
    if (endsWith(n, "torch")) {
        if (has(n, "wall_torch")) boxes({rot(B(7, 3, 11, 9, 13, 16), facing)});
        else boxes({B(7, 0, 7, 9, 10, 9)});
        return;
    }
    if (n == "lantern" || n == "soul_lantern") {
        if (prop(p, "hanging") == "true") boxes({B(5, 1, 5, 11, 8, 11), B(7, 8, 7, 9, 16, 9)});
        else boxes({B(5, 0, 5, 11, 7, 11), B(6, 7, 6, 10, 9, 10)});
        return;
    }
    if (n == "chain" || n == "iron_chain" || n == "end_rod" || n == "lightning_rod" || n == "bamboo") {
        int lo = (n == "end_rod" || n == "lightning_rod") ? 6 : 6, hi = 16 - lo;
        if (n == "chain" || n == "iron_chain") { lo = 7; hi = 9; }
        std::string axis = prop(p, "axis", "");
        if (axis.empty()) {
            std::string f = prop(p, "facing", "up");
            axis = (f == "up" || f == "down") ? "y" : (f == "east" || f == "west") ? "x" : "z";
        }
        if (axis == "x") boxes({B(0, lo, lo, 16, hi, hi)});
        else if (axis == "z") boxes({B(lo, lo, 0, hi, hi, 16)});
        else boxes({B(lo, 0, lo, hi, 16, hi)});
        return;
    }
    if (endsWith(n, "_button")) {
        std::string face = prop(p, "face", "wall");
        if (face == "floor") boxes({rot(B(5, 0, 6, 11, 2, 10), facing)});
        else if (face == "ceiling") boxes({rot(B(5, 14, 6, 11, 16, 10), facing)});
        else boxes({rot(B(5, 6, 14, 11, 10, 16), facing)});
        return;
    }
    if (n == "lever") { boxes({B(5, 0, 4, 11, 3, 12), B(7, 3, 7, 9, 10, 9)}); return; }
    if (endsWith(n, "_wall_sign")) { boxes({rot(B(0, 4, 14, 16, 12, 16), facing)}); return; }
    if (endsWith(n, "_wall_hanging_sign") || endsWith(n, "_hanging_sign")) { boxes({B(1, 0, 7, 15, 10, 9)}); return; }
    if (endsWith(n, "_sign")) { boxes({B(7, 0, 7, 9, 9, 9), B(0, 9, 7, 16, 16, 9)}); return; }
    if (endsWith(n, "_wall_banner")) { boxes({rot(B(1, 0, 14, 15, 16, 16), facing)}); return; }
    if (endsWith(n, "_banner")) { boxes({B(7, 0, 7, 9, 16, 9), B(1, 2, 7, 15, 16, 8)}); return; }
    if (endsWith(n, "_head") || endsWith(n, "_skull")) {
        if (has(n, "_wall_")) boxes({rot(B(4, 4, 8, 12, 12, 16), facing)});
        else boxes({B(4, 0, 4, 12, 8, 12)});
        return;
    }
    if (n == "flower_pot" || startsWith(n, "potted_")) {
        bi.kind = SH_BOXES;
        bx = {B(5, 0, 5, 11, 6, 11)};
        if (startsWith(n, "potted_")) bx.push_back(B(7, 6, 7, 9, 14, 9));
        return;
    }
    if (endsWith(n, "_bed")) { boxes({B(0, 0, 0, 16, 9, 16)}); return; }
    if (n == "chest" || n == "trapped_chest" || n == "ender_chest") { boxes({B(1, 0, 1, 15, 14, 15)}); return; }
    if (n == "cake" || endsWith(n, "candle_cake")) { boxes({B(1, 0, 1, 15, 8, 15)}); return; }
    if (endsWith(n, "candle")) { boxes({B(6, 0, 6, 10, 7, 10)}); return; }
    if (n == "campfire" || n == "soul_campfire") { boxes({B(0, 0, 0, 16, 7, 16)}); return; }
    if (n == "brewing_stand") { boxes({B(7, 0, 7, 9, 14, 9), B(2, 0, 2, 14, 2, 14)}); return; }
    if (n == "bell") { boxes({B(4, 4, 4, 12, 13, 12)}); return; }
    if (n == "conduit") { boxes({B(5, 5, 5, 11, 11, 11)}); return; }
    if (n == "sea_pickle" || n == "turtle_egg" || n == "frogspawn") { boxes({B(5, 0, 5, 11, 6, 11)}); return; }
    if (n == "cactus") { boxes({B(1, 0, 1, 15, 16, 15)}); return; }
    if (n == "anvil" || n == "chipped_anvil" || n == "damaged_anvil") {
        boxes({B(2, 0, 2, 14, 4, 14), B(4, 4, 4, 12, 10, 12), B(0, 10, 3, 16, 16, 13)});
        return;
    }
    if (n == "hopper") { boxes({B(0, 10, 0, 16, 16, 16), B(4, 4, 4, 12, 10, 12), B(6, 0, 6, 10, 4, 10)}); return; }
    if (n == "lectern") { boxes({B(0, 0, 0, 16, 2, 16), B(4, 2, 4, 12, 13, 12), B(0, 12, 0, 16, 16, 16)}); return; }
    if (n == "grindstone") { boxes({B(4, 4, 2, 12, 16, 14)}); return; }
    if (n == "dragon_egg") { boxes({B(1, 0, 1, 15, 16, 15)}); return; }
    if (n == "amethyst_cluster" || has(n, "amethyst_bud")) { boxes({B(4, 0, 4, 12, 7, 12)}); return; }
    if (n == "pointed_dripstone") { boxes({B(5, 0, 5, 11, 16, 11)}); return; }
    if (n == "scaffolding") { boxes({B(0, 14, 0, 16, 16, 16), B(0, 0, 0, 2, 14, 2), B(14, 0, 0, 16, 14, 2), B(0, 0, 14, 2, 14, 16), B(14, 0, 14, 16, 14, 16)}); return; }
    if (n == "tripwire_hook") { boxes({rot(B(6, 0, 14, 10, 10, 16), facing)}); return; }
    if (n == "nether_portal") {
        std::string ax = prop(p, "axis", "x");
        boxes({ax == "z" ? B(6, 0, 0, 10, 16, 16) : B(0, 0, 6, 16, 16, 10)});
        return;
    }
    if (n == "azalea" || n == "flowering_azalea") { boxes({B(0, 8, 0, 16, 16, 16), B(6, 0, 6, 10, 8, 10)}); return; }
    if (n == "big_dripleaf") { boxes({B(0, 11, 0, 16, 15, 16), B(7, 0, 7, 9, 11, 9)}); return; }
    if (n == "cocoa") { boxes({B(5, 3, 5, 11, 12, 11)}); return; }
    if (n == "chorus_plant") { boxes({B(3, 0, 3, 13, 16, 13)}); return; }
    if (n == "heavy_core") { boxes({B(4, 0, 4, 12, 8, 12)}); return; }
    if (n == "decorated_pot") { boxes({B(1, 0, 1, 15, 16, 15)}); return; }
    if (isPlant(n)) {
        bi.kind = SH_CROSS;
        bi.crossH = 14;
        if (n == "wheat" || n == "carrots" || n == "potatoes" || n == "beetroots") {
            int age = atoi(prop(p, "age", "7").c_str());
            bi.crossH = (uint8_t)std::max(3, std::min(16, 3 + age * 2));
        }
        if (n == "sugar_cane" || n == "kelp" || n == "kelp_plant" || n == "tall_grass" || n == "large_fern" ||
            n == "tall_seagrass" || n == "sunflower" || n == "lilac" || n == "rose_bush" || n == "peony" || n == "cobweb" ||
            n == "weeping_vines_plant" || n == "twisting_vines_plant" || n == "cave_vines_plant")
            bi.crossH = 16;
        return;
    }
}

} // namespace

BlockInfo makeBlockInfo(const std::string& state) {
    BlockInfo bi;
    std::string s = state;
    Props p;
    size_t br = s.find('[');
    if (br != std::string::npos) {
        std::string ps = s.substr(br + 1);
        if (!ps.empty() && ps.back() == ']') ps.pop_back();
        s = s.substr(0, br);
        size_t start = 0;
        while (start < ps.size()) {
            size_t comma = ps.find(',', start);
            if (comma == std::string::npos) comma = ps.size();
            std::string kv = ps.substr(start, comma - start);
            size_t eq = kv.find('=');
            if (eq != std::string::npos) p[kv.substr(0, eq)] = kv.substr(eq + 1);
            start = comma + 1;
        }
    }
    size_t colon = s.find(':');
    std::string n = colon == std::string::npos ? s : s.substr(colon + 1);
    for (char& c : n) c = (char)tolower((unsigned char)c);
    bi.baseName = n;

    if (n == "air" || n == "cave_air" || n == "void_air" || n == "structure_void" || n == "barrier" || n == "light" ||
        n == "moving_piston" || n.empty()) {
        bi.kind = SH_INVISIBLE;
        return bi;
    }

    ColorResult c = resolveColor(n);
    bi.color = c.rgb;
    bi.topColor = c.top;
    bi.alpha = c.alpha;

    // Kütük eksenine göre kesit rengi sadece dik kütükte üstte
    std::string axis = prop(p, "axis", "y");
    if (axis != "y") bi.topColor = bi.color;

    bi.kind = SH_FULL;
    makeShape(bi, n, p);
    if (bi.kind == SH_BOXES && bi.boxes.empty()) bi.kind = SH_INVISIBLE;
    if (bi.kind == SH_BOXES && bi.boxes.size() == 1) {
        const Box& b = bi.boxes[0];
        if (b.x0 == 0 && b.y0 == 0 && b.z0 == 0 && b.x1 == 16 && b.y1 == 16 && b.z1 == 16) bi.kind = SH_FULL;
    }
    // Su: akan su seviyesi
    if (n == "water" || n == "lava") {
        int level = atoi(prop(p, "level", "0").c_str());
        if (level > 0 && level < 8) {
            bi.kind = SH_BOXES;
            int h = std::max(2, 14 - level * 2);
            bi.boxes = {B(0, 0, 0, 16, h, 16)};
        }
    }
    bi.translucent = bi.alpha < 255;
    bi.opaqueFull = bi.kind == SH_FULL && !bi.translucent;
    return bi;
}
