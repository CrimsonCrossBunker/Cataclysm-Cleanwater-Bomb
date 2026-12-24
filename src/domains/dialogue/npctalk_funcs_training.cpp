#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "dialogue_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "activities/actor_defs_vehicle_leisure.h"

namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}

bool is_player_proxy_npc( const npc &actor )
{
    const auto *tag = actor.maybe_get_value( "mp_proxy" );
    return tag && tag->is_str() && tag->str() == "1";
}
} // namespace

static const efftype_id effect_asked_to_train( "asked_to_train" );

namespace
{
bool start_training_request( Character &teacher, const std::vector<Character *> &students,
                             const talk_function::teach_domain &domain, mission *reward_mission,
                             dialogue *conversation = nullptr, Character *explicit_patron = nullptr );
void request_remote_seminar( dialogue &conversation, npc &teacher, Character &payer,
                             const talk_function::teach_domain &domain );
}

namespace talk_function
{
std::string teach_domain::to_string() const
{
    std::string subject_name;
    if( skill.is_valid() ) {
        subject_name = skill->name();
    } else if( prof.is_valid() ) {
        subject_name = prof->name();
    } else if( style.is_valid() ) {
        subject_name = style->name.translated();
    } else if( spell.is_valid() ) {
        subject_name = spell->name.translated();
    }
    return subject_name;
}

void teach_domain::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "skill", skill );
    jsout.member( "prof", prof );
    jsout.member( "style", style );
    jsout.member( "spell", spell );
    jsout.end_object();
}

void teach_domain::deserialize( const JsonValue &jsin )
{
    JsonObject data = jsin.get_object();
    data.read( "skill", skill );
    data.read( "prof", prof );
    data.read( "style", style );
    data.read( "spell", spell );
}
} //namespace talk_function

void talk_function::start_training_npc( npc &p )
{
    teach_domain d;
    d.skill = p.chatbin.skill;
    d.style = p.chatbin.style;
    d.spell = p.chatbin.dialogue_spell;
    d.prof = p.chatbin.proficiency;
    std::vector<Character *> students;
    students.push_back( &p );
    start_training_gen( p.world()->player(),
                        students, d );
}

void talk_function::start_training( npc &p )
{
    teach_domain d;
    d.skill = p.chatbin.skill;
    d.style = p.chatbin.style;
    d.spell = p.chatbin.dialogue_spell;
    d.prof = p.chatbin.proficiency;
    cata_assert( p.world() != nullptr && p.world()->primary_avatar() != nullptr );
    std::vector<Character *> students;
    students.push_back( &p.world()->player() );
    start_training_gen( p, students, d );
}

void talk_function::start_training_seminar( npc &p )
{
    teach_domain d;
    d.skill = p.chatbin.skill;
    d.style = p.chatbin.style;
    d.spell = p.chatbin.dialogue_spell;
    d.prof = p.chatbin.proficiency;
    cata_assert( p.world() != nullptr && p.world()->creatures() != nullptr &&
                 p.world()->primary_avatar() != nullptr );
    std::vector<npc *> followers =
    p.world()->creatures()->get_npcs_if( [&p]( const npc & n ) {
        return n.is_player_ally() && n.is_following() &&
               ccb::domains::character::can_hear( n,  p.pos_bub(),
                       ccb::domains::character::get_shout_volume( p ) );
    } );
    std::vector<Character *> students;
    for( npc *n : followers ) {
        if( n && p.getID() != n->getID() ) {
            students.push_back( n );
        }
    }
    students.push_back( &p.world()->player() );

    std::vector<Character *> picked;
    std::function<bool( const Character * )> include_func = [&]( const Character * c ) {
        if( d.skill != skill_id() ) {
            return c->get_knowledge_level( d.skill ) < p.get_knowledge_level( d.skill );
        } else if( d.style != matype_id() ) {
            return !c->progression().martial_arts_data->has_martialart( d.style );
        } else if( d.prof != proficiency_id() ) {
            return !c->has_proficiency( d.prof );
        } else if( d.spell != spell_id() ) {
            const bool knows = c->progression().magic->knows_spell( d.spell );
            return !knows ||
                   c->progression().magic->get_spell( d.spell ).get_level(
                       c->world() != nullptr ? c->world() : p.world() ) <
                   p.progression().magic->get_spell( d.spell ).get_level( p.world() );
        }
        return false;
    };
    std::vector<int> selected = npcs_select_menu( students, _( "Who should participate?" ),
    [&include_func]( const Character * ch ) {
        return !include_func( ch );
    } );

    if( selected.empty() ) {
        return;
    }
    picked.reserve( selected.size() );
    for( int sel : selected ) {
        picked.emplace_back( students[sel] );
    }
    start_training_gen( p, picked, d );
}

void talk_function::start_training_gen( Character &teacher, std::vector<Character *> &students,
                                        teach_domain &d )
{
    npc *provider = teacher.as_npc();
    start_training_gen( teacher, students, d, provider ? provider->chatbin.mission_selected : nullptr );
}

namespace
{
struct training_terms {
    int cost = 0;
    time_duration duration = 0_turns;
};

std::optional<training_terms> price_training( const Character &teacher,
        const std::vector<Character *> &students, const talk_function::teach_domain &domain )
{
    training_terms result;
    int64_t cost = 0;
    for( const Character *student : students ) {
        time_duration duration;
        if( domain.skill != skill_id() &&
            student->get_knowledge_level( domain.skill ) < teacher.get_knowledge_level( domain.skill ) ) {
            cost += calc_skill_training_cost_char( teacher, *student, domain.skill );
            duration = calc_skill_training_time_char( teacher, *student, domain.skill );
        } else if( domain.style != matype_id() &&
                   !student->progression().martial_arts_data->has_martialart( domain.style ) ) {
            cost += calc_ma_style_training_cost( teacher, *student, domain.style );
            duration = calc_ma_style_training_time( teacher, *student, domain.style );
        } else if( domain.spell != spell_id() ) {
            cost += calc_spell_training_cost( teacher, *student, domain.spell );
            duration = calc_spell_training_time( teacher, *student, domain.spell );
        } else if( domain.prof != proficiency_id() ) {
            cost += calc_proficiency_training_cost( teacher, *student, domain.prof );
            duration = calc_proficiency_training_time( teacher, *student, domain.prof );
        } else {
            return std::nullopt;
        }
        result.duration = std::max( result.duration, duration );
    }
    if( cost < 0 || cost > std::numeric_limits<int>::max() ) {
        return std::nullopt;
    }
    result.cost = static_cast<int>( cost );
    return result;
}

bool course_is_offered( const Character &teacher, const Character &student,
                        const talk_function::teach_domain &domain )
{
    const auto contains = []( const auto & list, const auto & id ) {
        return std::find( list.begin(), list.end(), id ) != list.end();
    };
    if( domain.skill != skill_id() ) {
        return contains( ccb::domains::character::skills_offered_to( teacher,  &student ), domain.skill );
    }
    if( domain.style != matype_id() ) {
        return contains( ccb::domains::character::styles_offered_to( teacher,  &student ), domain.style );
    }
    if( domain.spell != spell_id() ) {
        return contains( ccb::domains::character::spells_offered_to( teacher,  &student ), domain.spell );
    }
    return domain.prof != proficiency_id() &&
           contains( ccb::domains::character::proficiencies_offered_to( teacher,  &student ), domain.prof );
}

bool within_training_range( const Character &teacher, const Character &student, const map &here )
{
    return here.inbounds( student.pos_abs() ) && student.posz() == teacher.posz() &&
           rl_dist( student.pos_abs(), teacher.pos_abs() ) <= SEEX * 2;
}

bool is_seminar_follower( const Character &teacher, const Character &student, const map &here,
                          const std::set<character_id> &roster )
{
    const npc *follower = student.as_npc();
    return follower && &student != &teacher && roster.count( follower->getID() ) != 0 &&
           !is_player_proxy_npc( *follower ) && !follower->has_native_player_control() &&
           follower->is_player_ally() && follower->is_following() &&
           ccb::domains::character::can_hear( *( follower ),  teacher.pos_bub( here ),
                   ccb::domains::character::get_shout_volume( teacher ) );
}

class training_group
{
    public:
        training_group( Character &teacher, const std::vector<Character *> &students,
                        const talk_function::teach_domain &domain )
            : teacher_( teacher ), domain_( domain ) {
            students_.reserve( students.size() );
            for( Character *student : students ) {
                students_.emplace_back( *student );
            }
        }

        std::vector<Character *> live_students() const {
            if( !teacher_ ) {
                return {};
            }
            std::vector<Character *> result;
            result.reserve( students_.size() );
            for( const character_action_guard &student : students_ ) {
                Character *live = student.get();
                if( !live ) {
                    return {};
                }
                result.push_back( live );
            }
            return result;
        }

        bool matches_offer( const character_action_guard &patron,
                            const training_terms &confirmed ) const {
            const Character *teacher = teacher_.get();
            const Character *payer = patron.get();
            if( !teacher || !payer || !payer->has_native_player_control() ||
                teacher->mind().activity || payer->mind().activity ||
                ( npc_trading::merchant( *teacher ) && teacher->has_effect( effect_asked_to_train ) ) ) {
                return false;
            }
            const map &here = target_map( *teacher );
            const bool npc_teacher = npc_trading::merchant( *teacher ) != nullptr;
            const auto students = live_students();
            std::set<character_id> roster;
            if( npc_teacher && std::any_of( students.begin(), students.end(),
            [payer]( const Character * student ) {
            return student != payer;
        } ) ) {
                ccb::sim::WorldRuntime *const rt = teacher->world();
                if( rt != nullptr ) {
                    roster = ccb::domains::game::get_follower_list( *rt );
                }
            }
            if( students.empty() || !here.inbounds( teacher->pos_abs() ) ||
                !within_training_range( *teacher, *payer, here ) ||
            std::any_of( students.begin(), students.end(), [&]( const Character * student ) {
            return student->mind().activity || !within_training_range( *teacher, *student, here ) ||
                       ( npc_teacher && student != payer &&
                         !is_seminar_follower( *teacher, *student, here, roster ) ) ||
                       !course_is_offered( *teacher, *student, domain_ );
            } ) ) {
                return false;
            }
            const auto current = price_training( *teacher, students, domain_ );
            return current && current->cost == confirmed.cost && current->duration == confirmed.duration;
        }

        bool begin( time_duration duration ) const {
            Character *teacher = teacher_.get();
            const auto students = live_students();
            if( !teacher || students.empty() ) {
                return false;
            }
            std::vector<character_id> ids;
            ids.reserve( students.size() );
            for( const Character *student : students ) {
                ids.push_back( student->getID() );
            }
            const auto assign = []( Character & participant, const training_activity_actor & actor ) {
                player_activity activity( actor );
                if( ( participant.world() == nullptr || participant.world()->primary_avatar() == nullptr ||
                      &participant != &participant.world()->player() ) &&
                    participant.has_native_player_control() ) {
                    activity.set_execution( activity_execution::authoritative );
                }
                participant.assign_activity( activity );
            };
            const character_id teacher_id = teacher->getID();
            assign( *teacher, training_activity_actor( duration, domain_, ids ) );
            if( teacher_ ) {
                teacher->add_effect( effect_asked_to_train, 6_hours );
            }
            for( const character_action_guard &student : students_ ) {
                Character *live = student.get();
                if( !teacher_ || !live ) {
                    return false;
                }
                assign( *live, training_activity_actor( duration, domain_, teacher_id ) );
            }
            return true;
        }

    private:
        character_action_guard teacher_;
        talk_function::teach_domain domain_;
        std::vector<character_action_guard> students_;
};

bool start_training_request( Character &teacher, const std::vector<Character *> &students,
                             const talk_function::teach_domain &domain, mission *reward_mission,
                             dialogue *conversation, Character *explicit_patron )
{
    if( students.empty() ||
    std::any_of( students.begin(), students.end(), [&]( const Character * student ) {
    return !student || student == &teacher;
} ) ) {
        return false;
    }
    const auto group = std::make_shared<training_group>( teacher, students, domain );
    if( group->live_students().empty() ) {
        return false;
    }
    const auto terms = price_training( teacher, students, domain );
    if( !terms ) {
        return false;
    }
    const auto avatar_student = std::find_if( students.begin(),
    students.end(), []( const Character * student ) {
        return student->world() != nullptr && student->world()->primary_avatar() != nullptr &&
               student == &student->world()->player();
    } );
    Character &payer = explicit_patron ? *explicit_patron :
                       avatar_student != students.end() ? **avatar_student : *students.front();
    const character_action_guard patron( payer );
    const bool remote = conversation && payer.has_native_player_control() &&
                        ( payer.world() == nullptr || payer.world()->primary_avatar() == nullptr ||
                          &payer != &payer.world()->player() );
    if( remote && !group->matches_offer( patron, *terms ) ) {
        return false;
    }
    if( npc *provider = teacher.has_native_player_control() ? nullptr : teacher.as_npc() ) {
        const bool reward = mission_dialogue::is_assigned_chatbin_mission_for(
                                *provider, payer.getID(), reward_mission ) &&
                            !reward_mission->generic_reward_claimed() &&
                            !reward_mission->has_failed() &&
                            reward_mission->is_complete( provider->getID(), payer );
        if( reward ) {
            if( !mission_dialogue::clear_mission_for_character(
                    *provider, payer, reward_mission, nullptr, false ) ) {
                return false;
            }
        } else if( !npc_trading::pay_npc( *provider, payer, terms->cost ) ) {
            if( remote && terms->cost > 0 ) {
                dialogue_trade_request payment;
                payment.title = _( "Pay for training" );
                payment.service_cost = terms->cost;
                payment.can_fulfill = [group, patron, confirmed = *terms]() {
                    return group->matches_offer( patron, confirmed );
                };
                payment.fulfill = [group, duration = terms->duration]() {
                    group->begin( duration );
                };
                return conversation->request_remote_trade( std::move( payment ) );
            }
            return false;
        }
        // The reward or debit is committed. Even if an activity callback
        // invalidates a participant, do not present the same enrollment again.
        group->begin( terms->duration );
        return true;
    }
    return group->begin( terms->duration );
}

void request_remote_seminar( dialogue &conversation, npc &teacher, Character &payer,
                             const talk_function::teach_domain &domain )
{
    const character_action_guard instructor( teacher );
    const character_action_guard patron( payer );
    const map &map_at_request = target_map( teacher );
    ccb::sim::WorldRuntime *const rt = teacher.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    const auto follower_ids = ccb::domains::game::get_follower_list( *rt );
    auto offered = std::make_shared<std::vector<character_action_guard>>();
    offered->emplace_back( payer );
    for( const character_id id : follower_ids ) {
        if( npc *follower = rt->creatures()->critter_by_id<npc>( id );
            follower && follower != &payer &&
            is_seminar_follower( teacher, *follower, map_at_request, follower_ids ) ) {
            offered->emplace_back( *follower );
        }
    }

    const auto available = [offered, instructor, patron, domain]() {
        std::vector<Character *> students;
        const Character *current_teacher = instructor.get();
        const Character *current_payer = patron.get();
        if( !current_teacher || !current_payer || !current_payer->has_native_player_control() ||
            !npc_trading::merchant( *current_teacher ) || current_teacher->mind().activity ||
            current_payer->mind().activity || current_teacher->has_effect( effect_asked_to_train ) ) {
            return students;
        }
        const map &here = target_map( *current_teacher );
        if( !here.inbounds( current_teacher->pos_abs() ) ||
            !within_training_range( *current_teacher, *current_payer, here ) ) {
            return students;
        }
        ccb::sim::WorldRuntime *const cur_rt = current_teacher->world();
        cata_assert( cur_rt != nullptr );
        const auto roster = ccb::domains::game::get_follower_list( *cur_rt );
        for( const character_action_guard &entry : *offered ) {
            Character *student = entry.get();
            if( student && !student->mind().activity &&
                within_training_range( *current_teacher, *student, here ) &&
                ( student == current_payer || is_seminar_follower( *current_teacher, *student, here, roster ) ) &&
                course_is_offered( *current_teacher, *student, domain ) ) {
                students.push_back( student );
            }
        }
        return students;
    };
    dialogue_seminar_request request;
    request.candidates = [available]() {
        std::vector<std::pair<character_id, std::string>> result;
        for( const Character *student : available() ) {
            result.emplace_back( student->getID(), student->get_name() );
        }
        return result;
    };
    request.enroll = [available, instructor, patron, domain]( dialogue & d,
    const std::vector<character_id> &chosen ) {
        Character *current_teacher = instructor.get();
        Character *current_payer = patron.get();
        if( !current_teacher || !current_payer || chosen.empty() ) {
            return false;
        }
        const std::set<character_id> chosen_ids( chosen.begin(), chosen.end() );
        std::vector<Character *> students;
        for( Character *candidate : available() ) {
            if( chosen_ids.count( candidate->getID() ) != 0 ) {
                students.push_back( candidate );
            }
        }
        if( students.size() != chosen.size() ) {
            return false;
        }
        return start_training_request( *current_teacher, students, domain,
                                       d.actor( true )->selected_mission(), &d, current_payer );
    };
    conversation.request_remote_seminar( std::move( request ) );
}
} // namespace

void talk_function::start_training_gen( Character &teacher, std::vector<Character *> &students,
                                        teach_domain &d, mission *reward_mission )
{
    start_training_request( teacher, students, d, reward_mission );
}

namespace mission_dialogue
{
void start_selected_training( dialogue &conversation )
{
    Character *student = resolve_dialogue_character( conversation, false );
    npc *teacher = resolve_dialogue_npc( conversation );
    ccb::sim::WorldRuntime *const rt =
        ( student != nullptr && student->world() != nullptr ) ? student->world() : conversation.world();
    if( !student || !teacher || student == teacher ||
        ( ( rt == nullptr || rt->primary_avatar() == nullptr || student != &rt->u() ) &&
          !conversation.const_actor( true )->has_chosen_training() ) ) {
        return;
    }
    talk_function::teach_domain domain = selected_training_domain( conversation, *teacher );
    std::vector<Character *> students{ student };
    start_training_request( *teacher, students, domain,
                            conversation.actor( true )->selected_mission(), &conversation );
    if( participants_live( conversation ) ) {
        talk_effect_t::update_missions( conversation );
    }
}

void start_selected_training_npc( dialogue &conversation )
{
    Character *teacher = resolve_dialogue_character( conversation, false );
    npc *student = resolve_dialogue_npc( conversation );
    ccb::sim::WorldRuntime *const rt =
        ( teacher != nullptr && teacher->world() != nullptr ) ? teacher->world() : conversation.world();
    if( !teacher || !student || teacher == student ||
        ( ( rt == nullptr || rt->primary_avatar() == nullptr || teacher != &rt->u() ) &&
          !conversation.const_actor( true )->has_chosen_training() ) ) {
        return;
    }
    talk_function::teach_domain domain = selected_training_domain( conversation, *student );
    std::vector<Character *> students{ student };
    start_training_request( *teacher, students, domain, nullptr, &conversation, teacher );
}

void start_selected_training_seminar( dialogue &conversation )
{
    Character *student = resolve_dialogue_character( conversation, false );
    npc *teacher = resolve_dialogue_npc( conversation );
    if( !student || !teacher || student == teacher ) {
        return;
    }
    talk_function::teach_domain domain = selected_training_domain( conversation, *teacher );
    ccb::sim::WorldRuntime *const rt =
        student->world() != nullptr ? student->world() : conversation.world();
    if( rt == nullptr || rt->primary_avatar() == nullptr || student != &rt->u() ) {
        if( student->has_native_player_control() &&
            conversation.const_actor( true )->has_chosen_training() ) {
            request_remote_seminar( conversation, *teacher, *student, domain );
        }
        return;
    }
    teacher->chatbin.store_chosen_training( domain.skill, domain.style, domain.spell,
                                            domain.prof );
    talk_function::start_training_seminar( *teacher );
}
} // namespace mission_dialogue
