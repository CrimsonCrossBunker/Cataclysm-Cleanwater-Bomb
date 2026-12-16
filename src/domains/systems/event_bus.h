#pragma once
#ifndef CATA_SRC_EVENT_BUS_H
#define CATA_SRC_EVENT_BUS_H

#include <utility>
#include <vector>

#include "domains/map/coords_fwd.h"
#include "core/world_services_fwd.h"
#include "domains/systems/event.h"

class Character;
class Creature;
class damage_event_participants;
class event_subscriber;
class item_location;
class map;
class vehicle;

namespace ccb::sim
{
struct DomainEvent;
class WorldMutationLog;
} // namespace ccb::sim

class domain_event_subscriber
{
    public:
        virtual ~domain_event_subscriber() = default;
        virtual void on_domain_event( const ccb::sim::DomainEvent &ev ) = 0;
};

class event_bus
{
    public:
        event_bus() = default;
        event_bus( const event_bus & ) = delete;
        event_bus &operator=( const event_bus & ) = delete;
        ~event_bus();
        void subscribe( event_subscriber * );
        void unsubscribe( event_subscriber * );
        void subscribe_domain( domain_event_subscriber *sub );
        void unsubscribe_domain( domain_event_subscriber *sub );

        void send( const cata::event & ) const;
        void send_character_damage( const cata::event &, const damage_event_participants & ) const;
        void send_with_talker( Creature *, Creature *, const cata::event & ) const;
        void send_with_talker( Creature *, item_location *, const cata::event & ) const;
        void send_with_talker( vehicle *alpha, Creature *, const cata::event &e ) const;
        void publish_domain_event( const ccb::sim::DomainEvent &ev ) const;
        void publish_mutation_log( const ccb::sim::WorldMutationLog &log ) const;
        template<event_type Type, typename... Args>
        void send( Args &&... args ) const {
            send( cata::event::make_at<Type>( calendar::now( world() ), std::forward<Args>( args )... ) );
        }
        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }
    private:
        std::vector<event_subscriber *> subscribers;
        std::vector<domain_event_subscriber *> domain_subscribers;
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
};

namespace cata_event_dispatch
{
void avatar_moves( const tripoint_abs_ms &old_abs_pos, Character &u, const map &m );
void character_moves( const tripoint_abs_ms &old_abs_pos, Character &who, const map &m );
} // namespace cata_event_dispatch

#endif // CATA_SRC_EVENT_BUS_H
