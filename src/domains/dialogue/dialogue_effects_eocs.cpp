#include "dialogue_internal.h"

namespace ccb::internal::dialogue_split::talk_effect_fun
{

namespace
{

talk_effect_fun_t::func throw_retired_eoc_effect( const JsonObject &jo, std::string_view member )
{
    if( !member.empty() || jo.size() != std::string_view::npos ) {
        jo.throw_error_at( member, "Dialogue EOC effect is retired; migrate to Lua Platform" );
    }
    return []( dialogue const & ) {
    };
}

} // namespace

talk_effect_fun_t::func f_run_eoc_selector( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    return throw_retired_eoc_effect( jo, member );
}

talk_effect_fun_t::func f_run_npc_eocs( const JsonObject &jo,
                                        std::string_view member, std::string_view, bool )
{
    return throw_retired_eoc_effect( jo, member );
}

talk_effect_fun_t::func f_run_monster_eocs( const JsonObject &jo,
        std::string_view member, std::string_view, bool )
{
    return throw_retired_eoc_effect( jo, member );
}

talk_effect_fun_t::func f_run_vehicle_eocs( const JsonObject &jo,
        std::string_view member, std::string_view, bool )
{
    return throw_retired_eoc_effect( jo, member );
}

talk_effect_fun_t::func f_run_fixed_zone_eocs( const JsonObject &jo,
        std::string_view member, std::string_view, bool )
{
    return throw_retired_eoc_effect( jo, member );
}

talk_effect_fun_t::func f_run_inv_eocs( const JsonObject &jo,
                                        std::string_view member, std::string_view, bool )
{
    return throw_retired_eoc_effect( jo, member );
}

talk_effect_fun_t::func f_map_run_item_eocs( const JsonObject &jo, std::string_view member,
        std::string_view, bool )
{
    return throw_retired_eoc_effect( jo, member );
}

talk_effect_fun_t::func f_map_run_eocs( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool )
{
    return throw_retired_eoc_effect( jo, member );
}

} // namespace ccb::internal::dialogue_split::talk_effect_fun
