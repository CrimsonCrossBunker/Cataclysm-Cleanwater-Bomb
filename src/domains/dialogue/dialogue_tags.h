#pragma once
#ifndef CATA_SRC_DOMAINS_DIALOGUE_DIALOGUE_TAGS_H
#define CATA_SRC_DOMAINS_DIALOGUE_DIALOGUE_TAGS_H

#include <string>

#include "domains/systems/type_id.h"

class Character;
class Creature;
class const_talker;
struct const_dialogue;

void parse_tags( std::string &phrase, const Character &u, const Creature &me,
                 const itype_id &item_type = itype_id::NULL_ID() );

void parse_tags( std::string &phrase, const Character &u, const Creature &me,
                 const_dialogue const &d, const itype_id &item_type = itype_id::NULL_ID() );

void parse_tags( std::string &phrase, const_talker const &u, const_talker const &me,
                 const_dialogue const &d,
                 const itype_id &item_type = itype_id::NULL_ID() );

#endif // CATA_SRC_DOMAINS_DIALOGUE_DIALOGUE_TAGS_H
