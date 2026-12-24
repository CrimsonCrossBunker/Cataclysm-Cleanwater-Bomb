
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#else

namespace cata::lua_platform
{

struct content_transaction::impl {};

content_transaction::content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{
}

content_transaction::~content_transaction() = default;

bool content_transaction::validate( const runtime &, bool, std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

bool content_transaction::apply( std::string &error, ccb::sim::WorldRuntime * )
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

bool content_transaction::validate_finalized( std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

void content_transaction::rollback() {}
void content_transaction::commit( ccb::sim::WorldRuntime * ) {}
void content_transaction::seal() {}
void content_transaction::discard() {}
std::string content_transaction::fingerprint() const
{
    return {};
}
bool content_transaction::was_applied() const
{
    return false;
}
bool content_transaction::find_item_handler( std::string_view, std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_damage_handler( std::string_view, std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_ammo_effect_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_addiction_type_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_character_modifier_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_weather_type_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_weather_debug_handler( std::string_view, bool,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_end_screen_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_activity_type_handler( std::string_view,
        std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_snippet_handler( std::string_view,
        std::string &category_id, std::string &handler_id ) const
{
    category_id.clear();
    handler_id.clear();
    return false;
}
bool content_transaction::find_magic_type_handler( std::string_view, std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_emission_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_overmap_terrain_handler(
    std::string_view, std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_overmap_special_handler(
    std::string_view, std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::has_overmap_special_handlers() const
{
    return false;
}
bool content_transaction::find_vehicle_part_handler(
    std::string_view, std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_plant_lifecycle_handler(
    std::string_view, std::string_view, std::string_view,
    std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
void invoke_damage_type_handler( std::string_view, std::string_view,
                                 Creature *, Creature *, std::string_view,
                                 double, double )
{
}

void invoke_ammo_effect_handler( std::string_view, Creature *, Creature *,
                                 const tripoint_bub_ms &, int )
{
}

std::optional<bool> invoke_addiction_type_handler(
    std::string_view, Character &, int, std::int64_t )
{
    return std::nullopt;
}

std::optional<double> invoke_character_modifier_handler(
    std::string_view, const Character &, std::string_view )
{
    return std::nullopt;
}

std::optional<bool> invoke_shop_condition_handler(
    std::string_view, std::string_view, std::string_view, std::string_view,
    std::string_view, std::string_view, const item *, const npc &, const Character & )
{
    return std::nullopt;
}

void invoke_overmap_terrain_handler(
    const oter_t &, std::string_view, const tripoint_abs_omt &,
    const tripoint_abs_omt &, const Character & )
{
}

bool has_overmap_special_handlers()
{
    return false;
}

std::optional<bool> invoke_overmap_special_condition_handler(
    std::string_view, const tripoint_abs_omt &, int, std::string_view, int, int )
{
    return std::nullopt;
}

void invoke_overmap_special_placement_handler(
    std::string_view, const tripoint_abs_omt &, int, std::string_view, int, int )
{
}

void invoke_vehicle_part_activation_handler(
    std::string_view, vehicle &, vehicle_part &, Character & )
{
}

std::optional<bool> invoke_computer_access_handler( computer &, Character & )
{
    return std::nullopt;
}

void invoke_character_start_handler(
    std::string_view, std::string_view, std::string_view, std::string_view,
    Character & )
{
}

void invoke_recipe_completion_handler(
    std::string_view, std::string_view, std::string_view, Character &, int )
{
}

std::optional<bool> invoke_trap_trigger_handler(
    std::string_view, std::string_view, std::string_view,
    const tripoint_abs_ms &, Creature *, const item * )
{
    return std::nullopt;
}

void invoke_plant_lifecycle_handlers(
    std::string_view, Character &, map &, const tripoint_bub_ms &,
    std::string_view, std::string_view, std::string_view, int, int,
    const std::map<std::string, std::string> &,
    const std::map<std::string, double> & )
{
}

void invoke_martial_art_handler( std::string_view, std::string_view,
                                 std::string_view, const std::string &, Character & )
{
}

void invoke_technique_application_handler(
    std::string_view, std::string_view, std::string_view,
    Character &, Creature &, int, int, double, std::string_view )
{
}

void invoke_item_consumption_handler(
    std::string_view, std::string_view, std::string_view, Character &, item & )
{
}

void invoke_weakpoint_effect_handler(
    std::string_view, std::string_view, std::string_view, std::string_view,
    Creature &, int, const weakpoint_attack & )
{
}

std::optional<bool> invoke_behavior_condition_handler(
    std::string_view, std::string_view, std::string_view,
    const Creature *, std::string_view )
{
    return std::nullopt;
}

std::optional<bool> invoke_shopkeeper_whitelist_handler(
    std::string_view, std::string_view, const item &, const npc & )
{
    return std::nullopt;
}

std::optional<double> invoke_behavior_score_handler(
    std::string_view, std::string_view, std::string_view,
    const Creature *, std::string_view )
{
    return std::nullopt;
}

std::optional<bool> invoke_monster_attack_handler(
    std::string_view, std::string_view, std::string_view, const Creature &, const Creature * )
{
    return std::nullopt;
}

void invoke_monster_attack_result_handler(
    std::string_view, std::string_view, std::string_view, std::string_view,
    Creature &, Creature *, int )
{
}

void invoke_monster_death_handler(
    std::string_view, std::string_view, std::string_view,
    Creature &, Creature *, const tripoint_abs_ms & )
{
}

std::optional<bool> invoke_npc_death_handler(
    std::string_view, std::string_view, std::string_view,
    npc &, Creature *, const tripoint_abs_ms & )
{
    return std::nullopt;
}

void invoke_examine_handler(
    std::string_view, std::string_view, std::string_view, std::string_view,
    Character &, const tripoint_bub_ms & )
{
}

std::optional<bool> invoke_mortar_condition_handler(
    std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<double> invoke_mortar_number_handler(
    std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<bool> invoke_monster_revive_handler(
    std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<bool> invoke_weather_type_handler( std::string_view, const w_point &,
        std::optional<bool> )
{
    return std::nullopt;
}

bool invoke_weather_debug_handler( std::string_view, bool, Character & )
{
    return false;
}

std::optional<bool> invoke_end_screen_handler( std::string_view, const Character & )
{
    return std::nullopt;
}

bool invoke_activity_type_handler( std::string_view, std::string_view,
                                   player_activity &, Character & )
{
    return false;
}

bool invoke_snippet_examine_handler( std::string_view, std::string_view,
                                     Character & )
{
    return false;
}

std::optional<double> invoke_magic_formula_handler(
    std::string_view, std::string_view, std::string_view,
    std::string_view, std::string_view, const Creature *, double )
{
    return std::nullopt;
}

std::optional<double> invoke_magic_type_number_handler(
    std::string_view, std::string_view, std::string_view, const Creature *, double )
{
    return std::nullopt;
}

void invoke_magic_type_failure_handler( std::string_view, std::string_view,
                                        Character & )
{
}

std::optional<emission_profile> invoke_emission_profile_handler(
    std::string_view, const tripoint_bub_ms &, const emission_profile & )
{
    return std::nullopt;
}

void notify_avatar_death( const Character & )
{
}

bool has_platform_item_use_handler( std::string_view )
{
    return false;
}

std::optional<int> invoke_platform_item_use_handler(
    Character *, item &, map *, const tripoint_bub_ms & )
{
    return std::nullopt;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
