#include "item_sub_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"

using namespace ccb::internal::item_sub_split;

namespace
{

void append_book_included_recipes_info( const islot_book &book, Character &player_character,
                                        std::vector<iteminfo> &info,
                                        const iteminfo_query *parts )
{
    std::vector<std::string> known_recipe_list;
    std::vector<std::string> learnable_recipe_list;
    std::vector<std::string> practice_recipe_list;
    std::vector<std::string> unlearnable_recipe_list;
    for( const islot_book::recipe_with_description_t &elem : book.recipes ) {
        const bool knows_it = player_character.knows_recipe( elem.recipe );
        // If the player knows it, they recognize it even if it's not clearly stated.
        if( elem.is_hidden() && !knows_it ) {
            continue;
        }
        const bool can_learn = player_character.get_knowledge_level( elem.recipe->skill_used ) >=
                               elem.skill_level;
        if( elem.recipe->is_practice() ) {
            const char *const format = can_learn ? "<dark>%s</dark>" : "<color_brown>%s</color>";
            practice_recipe_list.emplace_back( string_format( format, elem.recipe->result_name() ) );
        } else if( knows_it ) {
            // In case the recipe is known, but has a different name in the book, use the
            // real name to avoid confusing the player.
            known_recipe_list.emplace_back( string_format( "<bold>%s</bold>", elem.recipe->result_name() ) );
        } else if( !can_learn ) {
            unlearnable_recipe_list.emplace_back( string_format( "<color_brown>%s</color>",
                                                  elem.name( player_character.world() ) ) );
        } else {
            learnable_recipe_list.emplace_back( string_format( "<dark>%s</dark>",
                                                elem.name( player_character.world() ) ) );
        }
    }

    const std::size_t num_crafting_recipes = known_recipe_list.size() + learnable_recipe_list.size() +
            unlearnable_recipe_list.size();
    const std::size_t num_total_recipes = num_crafting_recipes + practice_recipe_list.size();
    if( num_total_recipes > 0 && parts->test( iteminfo_parts::DESCRIPTION_BOOK_RECIPES ) ) {
        std::vector<std::string> lines;
        if( num_crafting_recipes > 0 ) {
            lines.emplace_back(
                string_format( n_gettext( "This book contains %u crafting recipe.",
                                          "This book contains %u crafting recipes.",
                                          num_crafting_recipes ), num_crafting_recipes ) );
        }
        if( !known_recipe_list.empty() ) {
            lines.emplace_back( _( "You already know how to craft:" ) );
            lines.emplace_back( enumerate_lcsorted_with_limit( known_recipe_list ) );
        }
        if( !learnable_recipe_list.empty() ) {
            lines.emplace_back( _( "You understand how to craft:" ) );
            lines.emplace_back( enumerate_lcsorted_with_limit( learnable_recipe_list ) );
        }
        if( !unlearnable_recipe_list.empty() ) {
            lines.emplace_back( _( "You lack the skills to understand:" ) );
            lines.emplace_back( enumerate_lcsorted_with_limit( unlearnable_recipe_list ) );
        }
        if( !practice_recipe_list.empty() ) {
            lines.emplace_back( _( "This book can help you practice:" ) );
            lines.emplace_back( enumerate_lcsorted_with_limit( practice_recipe_list ) );
        }
        insert_separation_line( info );
        for( const std::string &recipe_line : lines ) {
            info.emplace_back( "DESCRIPTION", recipe_line );
        }
    }

    if( num_total_recipes < book.recipes.size() &&
        parts->test( iteminfo_parts::DESCRIPTION_BOOK_ADDITIONAL_RECIPES ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "It might help you figuring out some <good>more recipes</good>." ) );
    }
}

void append_tool_power_and_eport_info( const item &item_self, std::vector<iteminfo> &info,
                                       const iteminfo_query *parts,
                                       const ccb::sim::WorldRuntime *const world )
{
    // UPS, rechargeable power cells, and bionic power
    if( item_self.has_flag( flag_USE_UPS ) &&
        parts->test( iteminfo_parts::DESCRIPTION_RECHARGE_UPSMODDED ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This tool has been modified to use a <info>universal "
                              "power supply</info> and is <neutral>not compatible"
                              "</neutral> with <info>standard batteries</info>." ) );
    } else if( item_self.has_flag( flag_RECHARGE ) && item_self.has_flag( flag_NO_RELOAD ) &&
               parts->test( iteminfo_parts::DESCRIPTION_RECHARGE_NORELOAD ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This tool has a <info>rechargeable power cell</info> "
                              "and is <neutral>not compatible</neutral> with "
                              "<info>standard batteries</info>." ) );
    } else if( item_self.has_flag( flag_RECHARGE ) &&
               parts->test( iteminfo_parts::DESCRIPTION_RECHARGE_UPSCAPABLE ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This tool has a <info>rechargeable power cell</info> "
                              "and can be recharged in any <neutral>UPS-compatible "
                              "recharging station</neutral>. You could charge it with "
                              "<info>standard batteries</info>, but unloading it is "
                              "impossible." ) );
    } else if( item_self.has_flag( flag_USES_BIONIC_POWER ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This tool <info>runs on bionic power</info>." ) );
    } else if( item_self.has_flag( flag_BURNOUT ) && parts->test( iteminfo_parts::TOOL_BURNOUT ) ) {
        int percent_left = 0;
        if( ccb::domains::items::has_ammo_data( item_self ) ) {
            // Candle items that use ammo instead of charges
            // The capacity should never be zero but clang complains about it
            percent_left = 100 * item_self.ammo_remaining() / std::max( ccb::domains::items::ammo_capacity(
                               item_self,
                               ccb::domains::items::ammo_data( item_self )->ammo->type, false, world ), 1 );
        } else if( item_self.type->maximum_charges() > 0 ) {
            // Candle items that use charges instead of ammo
            percent_left = 100 * item_self.ammo_remaining() / item_self.type->maximum_charges();
        }

        std::string feedback;
        if( percent_left == 100 ) {
            feedback = _( "It's new, and ready to burn." );
        } else if( percent_left >= 75 ) {
            feedback = _( "Almost new, with much material to burn." );
        } else if( percent_left >= 50 ) {
            feedback = _( "More than a quarter has burned away." );
        } else if( percent_left >= 25 ) {
            feedback = _( "More than half has burned away." );
        } else if( percent_left >= 10 ) {
            feedback = _( "Less than a quarter left to burn." );
        } else {
            feedback = _( "Almost completely burned out." );
        }
        feedback = _( "<bold>Fuel</bold>: " ) + feedback;
        info.emplace_back( "DESCRIPTION", feedback );
    }

    std::string &eport = item_self.type->tool->e_port;
    if( !eport.empty() ) {
        std::string compat;
        compat += _( "* This device has electronic port type: " ) + colorize( _( eport ), c_light_green );
        std::vector<std::string> &eport_banned = item_self.type->tool->e_ports_banned;
        if( !eport_banned.empty() ) {
            compat += _( "\n* This device does not support transfer to e-port types: " );
            for( std::string &s : eport_banned ) {
                compat += colorize( _( s ), c_yellow );
            }
        }
        info.emplace_back( "DESCRIPTION", compat );
    }
}

void append_tool_saved_recipes_info( const item &item_self, Character &player_character,
                                     std::vector<iteminfo> &info, const iteminfo_query *parts )
{
    //TODO: REMOVE THIS
    // Display e-ink tablet copied recipes from SD cards
    const std::set<recipe_id> saved_recipes = ccb::domains::items::get_saved_recipes( item_self );
    if( saved_recipes.empty() ) {
        return;
    }
    std::vector<std::string> known_recipe_list;
    std::vector<std::string> learnable_recipe_list;
    std::vector<std::string> unlearnable_recipe_list;

    for( const recipe_id &rid : saved_recipes ) {
        const recipe *r = &rid.obj();

        const bool knows_it = player_character.knows_recipe( r );
        const bool can_learn = player_character.get_skill_level( r->skill_used ) >= r->difficulty;

        // In case the recipe is known, but has a different name in the item, use the
        // real name to avoid confusing the player.
        const std::string name = r->result_name();

        if( knows_it ) {
            known_recipe_list.emplace_back( "<bold>" + name + "</bold>" );
        } else if( !can_learn ) {
            unlearnable_recipe_list.emplace_back( "<color_brown>" + name + "</color>" );
        } else {
            learnable_recipe_list.emplace_back( "<dark>" + name + "</dark>" );
        }
    }

    int total_recipes = known_recipe_list.size() + learnable_recipe_list.size() +
                        unlearnable_recipe_list.size();

    if( ( !known_recipe_list.empty() || !learnable_recipe_list.empty() ||
          !unlearnable_recipe_list.empty() ) &&
        parts->test( iteminfo_parts::DESCRIPTION_BOOK_RECIPES ) ) {
        const std::string recipe_line =
            string_format( n_gettext( "Contains %1$d copied crafting recipe:",
                                      "Contains %1$d copied crafting recipes:",
                                      total_recipes ), total_recipes );

        insert_separation_line( info );
        info.emplace_back( "DESCRIPTION", recipe_line );

        if( !known_recipe_list.empty() ) {
            const std::string line =
                string_format( n_gettext( "\nYou already know %1$d recipe:\n%2$s",
                                          "\nYou already know %1$d recipes:\n%2$s",
                                          known_recipe_list.size() ),
                               known_recipe_list.size(), enumerate_lcsorted_with_limit( known_recipe_list ) );

            info.emplace_back( "DESCRIPTION", line );
        }

        if( !learnable_recipe_list.empty() ) {
            const std::string line =
                string_format( n_gettext( "\nYou have the skills to craft %1$d recipe:\n%2$s",
                                          "\nYou have the skills to craft %1$d recipes:\n%2$s",
                                          learnable_recipe_list.size() ),
                               learnable_recipe_list.size(), enumerate_lcsorted_with_limit( learnable_recipe_list ) );

            info.emplace_back( "DESCRIPTION", line );
        }

        if( !unlearnable_recipe_list.empty() ) {
            const std::string line =
                string_format( n_gettext( "\nYou lack the skills to craft %1$d recipe:\n%2$s",
                                          "\nYou lack the skills to craft %1$d recipes:\n%2$s",
                                          unlearnable_recipe_list.size() ),
                               unlearnable_recipe_list.size(), enumerate_lcsorted_with_limit( unlearnable_recipe_list ) );

            info.emplace_back( "DESCRIPTION", line );
        }
    }
}

void append_tool_ebook_recipes_info( const item &item_self, Character &player_character,
                                     std::vector<iteminfo> &info, const iteminfo_query *parts )
{
    // Display e-ink tablet ebook recipes
    if( !ccb::domains::items::is_estorage( item_self ) ||
        ccb::domains::items::is_broken_on_active( item_self ) ||
        !ccb::domains::items::is_browsed( item_self ) ) {
        return;
    }
    std::vector<std::string> known_recipe_list;
    std::vector<std::string> learnable_recipe_list;
    std::vector<std::string> unlearnable_recipe_list;
    std::vector<const item *> book_list = ccb::domains::items::ebooks( item_self );
    int total_ebooks = book_list.size();

    for( const item *ebook : book_list ) {
        const islot_book &book = *ebook->type->book;
        for( const islot_book::recipe_with_description_t &elem : book.recipes ) {
            const bool knows_it = player_character.knows_recipe( elem.recipe );
            const bool can_learn = player_character.get_skill_level( elem.recipe->skill_used ) >=
                                   elem.skill_level;
            // If the player knows it, they recognize it even if it's not clearly stated.
            if( elem.is_hidden() && !knows_it ) {
                continue;
            }

            // In case the recipe is known, but has a different name in the book, use the
            // real name to avoid confusing the player.
            const std::string name = elem.recipe->result_name( /*decorated=*/true, player_character.world() );

            if( knows_it ) {
                std::string recipe_formated = "<bold>" + name + "</bold>";
                if( known_recipe_list.end() == std::find( known_recipe_list.begin(), known_recipe_list.end(),
                        name ) ) {
                    known_recipe_list.emplace_back( "<bold>" + name + "</bold>" );
                }
            } else if( !can_learn ) {
                std::string recipe_formated = "<color_brown>" + elem.name( player_character.world() ) + "</color>";
                if( unlearnable_recipe_list.end() == std::find( unlearnable_recipe_list.begin(),
                        unlearnable_recipe_list.end(), recipe_formated ) ) {
                    unlearnable_recipe_list.emplace_back( recipe_formated );
                }
            } else {
                std::string recipe_formated = "<dark>" + elem.name( player_character.world() ) + "</dark>";
                if( learnable_recipe_list.end() == std::find( learnable_recipe_list.begin(),
                        learnable_recipe_list.end(), recipe_formated ) ) {
                    learnable_recipe_list.emplace_back( "<dark>" + elem.name( player_character.world() ) + "</dark>" );
                }
            }
        }
    }

    int total_recipes = known_recipe_list.size() + learnable_recipe_list.size() +
                        unlearnable_recipe_list.size();

    if( ( !known_recipe_list.empty() || !learnable_recipe_list.empty() ||
          !unlearnable_recipe_list.empty() ) &&
        parts->test( iteminfo_parts::DESCRIPTION_BOOK_RECIPES ) ) {
        std::string recipe_line =
            string_format( n_gettext( "Contains %1$d unique crafting recipe,",
                                      "Contains %1$d unique crafting recipes,",
                                      total_recipes ), total_recipes );
        std::string source_line =
            string_format( n_gettext( "from %1$d stored e-book:",
                                      "from %1$d stored e-books:",
                                      total_ebooks ), total_ebooks );

        insert_separation_line( info );
        info.emplace_back( "DESCRIPTION", recipe_line );
        info.emplace_back( "DESCRIPTION", source_line );

        if( !known_recipe_list.empty() ) {
            const std::string line =
                string_format( n_gettext( "\nYou already know %1$d recipe:\n%2$s",
                                          "\nYou already know %1$d recipes:\n%2$s",
                                          known_recipe_list.size() ),
                               known_recipe_list.size(), enumerate_lcsorted_with_limit( known_recipe_list ) );

            info.emplace_back( "DESCRIPTION", line );
        }

        if( !learnable_recipe_list.empty() ) {
            std::string line =
                string_format( n_gettext( "\nYou have the skills to craft %1$d recipe:\n%2$s",
                                          "\nYou have the skills to craft %1$d recipes:\n%2$s",
                                          learnable_recipe_list.size() ),
                               learnable_recipe_list.size(), enumerate_lcsorted_with_limit( learnable_recipe_list ) );

            info.emplace_back( "DESCRIPTION", line );
        }

        if( !unlearnable_recipe_list.empty() ) {
            std::string line =
                string_format( n_gettext( "\nYou lack the skills to craft %1$d recipe:\n%2$s",
                                          "\nYou lack the skills to craft %1$d recipes:\n%2$s",
                                          unlearnable_recipe_list.size() ),
                               unlearnable_recipe_list.size(), enumerate_lcsorted_with_limit( unlearnable_recipe_list ) );

            info.emplace_back( "DESCRIPTION", line );
        }
    }
}

} // namespace

void ccb::domains::items::book_info( const item &item_self,  std::vector<iteminfo> &info,
                                     const iteminfo_query *parts, int /* batch */,
                                     bool /* debug */, const ccb::sim::WorldRuntime *world )
{
    if( !item_self.is_book() || world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }

    insert_separation_line( info );
    const islot_book &book = *item_self.type->book;
    Character &player_character = world->u();
    // Some things about a book you CAN tell by it's cover.
    if( !book.skill && !item_self.type->can_use( "MA_MANUAL" ) &&
        parts->test( iteminfo_parts::BOOK_SUMMARY ) &&
        ccb::domains::character::studied_all_recipes( player_character,  *item_self.type ) ) {
        info.emplace_back( "BOOK", _( "Just for fun." ) );
    }

    if( item_self.type->can_use( "MA_MANUAL" ) && parts->test( iteminfo_parts::BOOK_SUMMARY ) ) {
        info.emplace_back( "BOOK",
                           _( "Some sort of <info>martial arts training "
                              "manual</info>." ) );
        if( player_character.has_identified( item_self.typeId() ) ) {
            const matype_id style_to_learn = martial_art_learned_from( *item_self.type );
            info.emplace_back( "BOOK",
                               string_format( _( "You can learn <info>%s</info> style "
                                                 "from it." ), style_to_learn->name ) );
            info.emplace_back( "BOOK",
                               string_format( _( "This fighting style is <info>%s</info> "
                                                 "to learn." ),
                                              martialart_difficulty( style_to_learn ) ) );
            info.emplace_back( "BOOK",
                               string_format( _( "It'd be easier to master if you'd have "
                                                 "skill expertise in <info>%s</info>." ),
                                              style_to_learn->primary_skill->name() ) );
        }
    }
    if( book.req == 0 && parts->test( iteminfo_parts::BOOK_REQUIREMENTS_BEGINNER ) ) {
        info.emplace_back( "BOOK", _( "It can be <info>understood by "
                                      "beginners</info>." ) );
    }
    if( player_character.has_identified( item_self.typeId() ) ) {
        if( book.skill ) {
            const SkillLevel &skill = player_character.get_skill_level_object( book.skill );
            if( skill.can_train() && parts->test( iteminfo_parts::BOOK_SKILLRANGE_MAX ) ) {
                const std::string skill_name = book.skill->name();
                std::string fmt;
                if( book.level != 0 ) {
                    fmt = string_format( _( "Can bring your <info>%s skill to</info> "
                                            "<num>." ), skill_name );
                    info.emplace_back( "BOOK", "", fmt, iteminfo::no_flags, book.level );
                }
                fmt = string_format( _( "Your current <stat>%s skill</stat> is <num>." ),
                                     skill_name );
                info.emplace_back( "BOOK", "", fmt, iteminfo::no_flags, skill.knowledgeLevel() );
            }

            if( book.req != 0 && parts->test( iteminfo_parts::BOOK_SKILLRANGE_MIN ) ) {
                const std::string fmt = string_format(
                                            _( "<info>Requires %s level</info> <num> to "
                                               "understand." ), book.skill.obj().name() );
                info.emplace_back( "BOOK", "", fmt,
                                   iteminfo::lower_is_better, book.req );
            }
        }

        if( book.intel != 0 && parts->test( iteminfo_parts::BOOK_REQUIREMENTS_INT ) ) {
            info.emplace_back( "BOOK", "",
                               _( "Requires <info>intelligence of</info> <num> to easily "
                                  "read." ), iteminfo::lower_is_better, book.intel );
        }
        if( ccb::domains::character::book_fun_for( player_character,  item_self, player_character ) != 0 &&
            parts->test( iteminfo_parts::BOOK_MORALECHANGE ) ) {
            info.emplace_back( "BOOK", "",
                               _( "Reading this book affects your morale by <num>" ),
                               iteminfo::show_plus, ccb::domains::character::book_fun_for( player_character,  item_self,
                                       player_character ) );
        }
        if( parts->test( iteminfo_parts::BOOK_TIMEPERCHAPTER ) ) {
            std::string fmt = n_gettext(
                                  "A chapter of this book takes <num> <info>minute to "
                                  "read</info>.",
                                  "A chapter of this book takes <num> <info>minutes to "
                                  "read</info>.", to_minutes<int>( book.time ) );
            if( item_self.type->use_methods.count( "MA_MANUAL" ) ) {
                fmt = n_gettext(
                          "<info>A training session</info> with this book takes "
                          "<num> <info>minute</info>.",
                          "<info>A training session</info> with this book takes "
                          "<num> <info>minutes</info>.", to_minutes<int>( book.time ) );
            }
            info.emplace_back( "BOOK", "", fmt,
                               iteminfo::lower_is_better, to_minutes<int>( book.time ) );
        }

        if( book.chapters > 0 && parts->test( iteminfo_parts::BOOK_NUMUNREADCHAPTERS ) ) {
            const int unread = ccb::domains::items::get_remaining_chapters( item_self,  player_character );
            std::string fmt = n_gettext( "This book has <num> <info>unread chapter</info>.",
                                         "This book has <num> <info>unread chapters</info>.",
                                         unread );
            info.emplace_back( "BOOK", "", fmt, iteminfo::no_flags, unread );
        }

        if( !book.proficiencies.empty() ) {
            const auto enumerate_profs = []( const book_proficiency_bonus & prof ) {
                return prof.id->name();
            };
            const std::string profs = string_format(
                                          _( "This book can help with the following proficiencies: %s" ),
                                          enumerate_as_string( book.proficiencies, enumerate_profs ) );
            info.emplace_back( "BOOK", profs );
        }

        if( parts->test( iteminfo_parts::BOOK_INCLUDED_RECIPES ) ) {
            append_book_included_recipes_info( book, player_character, info, parts );
        }

    } else {
        if( parts->test( iteminfo_parts::BOOK_UNREAD ) ) {
            info.emplace_back( "BOOK", _( "You need to <info>read this book to see its contents</info>." ) );
        }
    }
}

void ccb::domains::items::battery_info( const item &item_self,  std::vector<iteminfo> &info,
                                        const iteminfo_query * /*parts*/,
                                        int /*batch*/, bool /*debug*/ )
{
    if( !ccb::domains::items::is_vehicle_battery( item_self ) ) {
        return;
    }

    std::string info_string;
    if( item_self.type->battery->max_capacity < 1_J ) {
        info_string = string_format( _( "<bold>Capacity</bold>: %dmJ" ),
                                     to_millijoule( item_self.type->battery->max_capacity ) );
    } else if( item_self.type->battery->max_capacity < 1_kJ ) {
        info_string = string_format( _( "<bold>Capacity</bold>: %dJ" ),
                                     to_joule( item_self.type->battery->max_capacity ) );
    } else if( item_self.type->battery->max_capacity >= 1_kJ ) {
        info_string = string_format( _( "<bold>Capacity</bold>: %dkJ" ),
                                     to_kilojoule( item_self.type->battery->max_capacity ) );
    }
    insert_separation_line( info );
    info.emplace_back( "BATTERY", info_string );
}

void ccb::domains::items::tool_info( const item &item_self,  std::vector<iteminfo> &info,
                                     const iteminfo_query *parts, int /*batch*/,
                                     bool /*debug*/, const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }
    Character &player_character = world->u();

    if( !item_self.is_tool() ) {
        return;
    }

    insert_separation_line( info );
    if( !item_self.ammo_types().empty() && parts->test( iteminfo_parts::TOOL_CHARGES ) ) {
        info.emplace_back( "TOOL", string_format( _( "<bold>Charges</bold>: %d" ),
                           item_self.ammo_remaining( ) ) );
    }

    if( !ccb::domains::items::magazine_integral( item_self ) ) {
        const std::vector<const item *> loaded_mags = ccb::domains::items::magazines_current( item_self );
        if( !loaded_mags.empty() && parts->test( iteminfo_parts::TOOL_MAGAZINE_CURRENT ) ) {
            std::string mag_names;
            for( size_t i = 0; i < loaded_mags.size(); ++i ) {
                if( i > 0 ) {
                    mag_names += ", ";
                }
                mag_names += loaded_mags[i]->tname();
            }
            info.emplace_back( "TOOL",
                               n_gettext( "Magazine: ", "Magazines: ", loaded_mags.size() ),
                               string_format( "<stat>%s</stat>", mag_names ) );
        }

        if( parts->test( iteminfo_parts::TOOL_MAGAZINE_COMPATIBLE ) ) {
            if( ccb::domains::items::uses_magazine( item_self ) ) {
                info.emplace_back( "DESCRIPTION",
                                   ccb::domains::items::print_compatible_mags_or_flags( item_self, world ) );
            }
        }
    } else if( !item_self.ammo_types().empty() && parts->test( iteminfo_parts::TOOL_CAPACITY ) ) {
        for( const ammotype &at : item_self.ammo_types() ) {
            info.emplace_back(
                "TOOL",
                "",
                string_format(
                    n_gettext(
                        "Maximum <num> charge of %s.",
                        "Maximum <num> charges of %s.",
                        ccb::domains::items::ammo_capacity( item_self, at, false, world ) ),
                    at->name() ),
                iteminfo::no_flags,
                ccb::domains::items::ammo_capacity( item_self, at, false, world ) );
        }
    }

    append_tool_power_and_eport_info( item_self, info, parts, world );
    append_tool_saved_recipes_info( item_self, player_character, info, parts );
    append_tool_ebook_recipes_info( item_self, player_character, info, parts );
}

void ccb::domains::items::actions_info( const item &item_self,  std::vector<iteminfo> &info,
                                        const iteminfo_query *parts,
                                        int /*batch*/, bool /*debug*/ )
{

    const std::map<std::string, use_function> &use_methods = item_self.type->use_methods;
    if( use_methods.empty() || !parts->test( iteminfo_parts::ACTIONS ) ) {
        return;
    }
    insert_separation_line( info );
    std::string actions = enumerate_as_string( use_methods,
    []( const std::pair<std::string, use_function> &val ) {
        return string_format( "<info>%s</info>", val.second.get_name() );
    } );
    info.emplace_back( "DESCRIPTION", string_format( _( "<bold>Actions</bold>: %s" ), actions ) );
}

void ccb::domains::items::component_info( const item &item_self,  std::vector<iteminfo> &info,
        const iteminfo_query *parts, int /*batch*/,
        bool /*debug*/ )
{
    if( item_self.components.empty() ||
        !parts->test( iteminfo_parts::DESCRIPTION_COMPONENTS_MADEFROM ) ) {
        return;
    }
    if( item_self.is_craft() ) {
        info.emplace_back( "DESCRIPTION", string_format( _( "Using: %s" ),
                           ccb::domains::items::components_to_string( item_self ) ) );
    } else {
        info.emplace_back( "DESCRIPTION", string_format( _( "Made from: %s" ),
                           ccb::domains::items::components_to_string( item_self ) ) );
    }
}

