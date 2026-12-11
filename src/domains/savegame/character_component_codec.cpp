#include "domains/savegame/character_component_codec.h"

#include "domains/character/character_components.h"
#include "protocol/component_schema.h"

namespace ccb::domains::savegame
{

const ccb::protocol::component_schema<ccb::domains::character::CharacterIdentity> &
character_identity_scalar_schema()
{
    using Ident = ccb::domains::character::CharacterIdentity;
    static const ccb::protocol::component_schema<Ident> schema{
        "character_identity_scalars",
        CHARACTER_COMPONENT_SCHEMA_VERSION,
        {
            ccb::protocol::make_string_field( "name", &Ident::name ),
            ccb::protocol::make_string_field( "custom_profession", &Ident::custom_profession ),
            ccb::protocol::make_int_field( "base_age", &Ident::init_age, 25 ),
            ccb::protocol::make_int_field( "base_height", &Ident::init_height, 175 ),
            ccb::protocol::make_int_field( "kill_xp", &Ident::kill_xp, 0 ),
        }
    };
    return schema;
}

const ccb::protocol::component_schema<ccb::domains::character::CharacterBody> &
character_body_scalar_schema()
{
    using Body = ccb::domains::character::CharacterBody;
    static const ccb::protocol::component_schema<Body> schema{
        "character_body_scalars",
        CHARACTER_COMPONENT_SCHEMA_VERSION,
        {
            ccb::protocol::make_int_field( "str_max", &Body::str_max, 8 ),
            ccb::protocol::make_int_field( "dex_max", &Body::dex_max, 8 ),
            ccb::protocol::make_int_field( "int_max", &Body::int_max, 8 ),
            ccb::protocol::make_int_field( "per_max", &Body::per_max, 8 ),
            ccb::protocol::make_bool_field( "blood_rh_factor", &Body::blood_rh_factor, false ),
            ccb::protocol::make_int_field( "avg_nat_bpm", &Body::avg_nat_bpm, 80 ),
        }
    };
    return schema;
}

const ccb::protocol::component_schema<ccb::domains::character::CharacterMetabolism> &
character_metabolism_scalar_schema()
{
    using Met = ccb::domains::character::CharacterMetabolism;
    static const ccb::protocol::component_schema<Met> schema{
        "character_metabolism_scalars",
        CHARACTER_COMPONENT_SCHEMA_VERSION,
        {
            ccb::protocol::make_int_field( "healthy", &Met::lifestyle, 0 ),
            ccb::protocol::make_int_field( "healthy_mod", &Met::daily_health, 0 ),
            ccb::protocol::make_int_field( "health_tally", &Met::health_tally, 0 ),
            ccb::protocol::make_int_field( "sensitive", &Met::sensitive, 100 ),
            ccb::protocol::make_int_field( "sensitive_mod", &Met::sensitive_mod, 100 ),
            ccb::protocol::make_int_field( "thirst", &Met::thirst, 0 ),
            ccb::protocol::make_int_field( "hunger", &Met::hunger, 0 ),
            ccb::protocol::make_int_field( "sleepiness", &Met::sleepiness, 0 ),
            ccb::protocol::make_int_field( "cardio_acc", &Met::cardio_acc, 1000 ),
            ccb::protocol::make_int_field( "sleep_deprivation", &Met::sleep_deprivation, 0 ),
            ccb::protocol::make_int_field(
                "stored_calories",
                &Met::stored_calories,
                0,
                1U,
                {},
                ccb::protocol::legacy_scale_rule{ 31U, 1000, 1, true } ),
            ccb::protocol::make_int_field( "radiation", &Met::radiation, 0 ),
            ccb::protocol::make_int_field( "stamina", &Met::stamina, 0 ),
            ccb::protocol::make_int_field( "pkill", &Met::pkill, 0 ),
            ccb::protocol::make_int_field( "stim", &Met::stim, 0 ),
            ccb::protocol::make_int_field( "oxygen", &Met::oxygen, 0 ),
        }
    };
    return schema;
}

const ccb::protocol::component_schema<ccb::domains::character::CharacterMind> &
character_mental_metrics_schema()
{
    using Mind = ccb::domains::character::CharacterMind;
    static const ccb::protocol::component_schema<Mind> schema{
        "character_mental_metrics",
        CHARACTER_COMPONENT_SCHEMA_VERSION,
        {
            ccb::protocol::make_int_field(
                "guilt_kills", &Mind::mental_metric_guilt_kills, 0 ),
            ccb::protocol::make_int_field(
                "human_dissections", &Mind::mental_metric_human_dissections, 0 ),
            ccb::protocol::make_int_field(
                "cannibalism", &Mind::mental_metric_cannibalism, 0 ),
        }
    };
    return schema;
}

} // namespace ccb::domains::savegame
