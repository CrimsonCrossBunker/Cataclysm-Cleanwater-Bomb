#pragma once
#ifndef CATA_SRC_CREATURE_HDR_MEMBERS_H
#define CATA_SRC_CREATURE_HDR_MEMBERS_H

        anatomy_id get_anatomy() const;
        void set_anatomy( const anatomy_id &anat );

        bodypart_id get_random_body_part( bool main = false ) const;
        std::vector<bodypart_id> get_all_body_parts( get_body_part_flags = get_body_part_flags::none )
        const;
        std::vector<bodypart_id> get_all_body_parts_of_type( bp_type part_type,
                get_body_part_flags flags = get_body_part_flags::none ) const;
        bodypart_id get_random_body_part_of_type( bp_type part_type ) const;
        bodypart_id get_root_body_part() const;
        std::vector<bodypart_id> get_all_body_parts_with_flag( const json_character_flag &flag ) const;
        body_part_set get_drenching_body_parts( bool upper = true, bool mid = true,
                                                bool lower = true ) const;
        std::vector<bodypart_id> get_ground_contact_bodyparts( bool arms_legs = false ) const;
        std::string string_for_ground_contact_bodyparts( const std::vector<bodypart_id> &bps ) const;
        int get_num_body_parts_of_type( bp_type part_type ) const;
        int get_num_broken_body_parts_of_type( bp_type part_type ) const;

        const std::map<bodypart_str_id, bodypart> &get_body() const;
        void set_body();
        /// Does not fire debugmsg if part does not exist; get_part fires debugmsg unless checked first.
        bool has_part( const bodypart_id &id, body_part_filter filter = body_part_filter::strict ) const;
        bodypart *get_part( const bodypart_id &id );
        const bodypart *get_part( const bodypart_id &id ) const;
        bodypart_id get_part_id( const bodypart_id &id,
                                 body_part_filter filter = body_part_filter::next_best, bool suppress_debugmsg = false ) const;

        int get_part_hp_cur( const bodypart_id &id ) const;
        int get_part_hp_max( const bodypart_id &id ) const;
        int get_part_healed_total( const bodypart_id &id ) const;
        int get_part_damage_disinfected( const bodypart_id &id ) const;
        int get_part_damage_bandaged( const bodypart_id &id ) const;
        int get_part_drench_capacity( const bodypart_id &id ) const;
        int get_part_wetness( const bodypart_id &id ) const;
        units::temperature get_part_temp_cur( const bodypart_id &id ) const;
        units::temperature get_part_temp_conv( const bodypart_id &id ) const;
        int get_part_frostbite_timer( const bodypart_id &id ) const;
        std::array<int, NUM_WATER_TOLERANCE> get_part_mut_drench( const bodypart_id &id ) const;
        float get_part_wetness_percentage( const bodypart_id &id ) const;
        bool compare_encumbrance_data( const bodypart_id &id_a, const bodypart_id &id_b ) const;
        int get_part_encumbrance( const bodypart_id &id ) const;
        int get_part_layer_penalty( const bodypart_id &id ) const;

        virtual void set_part_hp_cur( const bodypart_id &id, int set );
        void set_part_hp_max( const bodypart_id &id, int set );
        void set_part_healed_total( const bodypart_id &id, int set );
        void set_part_damage_disinfected( const bodypart_id &id, int set );
        void set_part_damage_bandaged( const bodypart_id &id, int set );
        void set_part_encumbrance_data( const bodypart_id &id, const encumbrance_data &set );
        void set_part_wetness( const bodypart_id &id, int set );
        void set_part_temp_cur( const bodypart_id &id, units::temperature set );
        void set_part_temp_conv( const bodypart_id &id, units::temperature set );
        void set_part_frostbite_timer( const bodypart_id &id, int set );
        void set_part_mut_drench( const bodypart_id &id, std::pair<water_tolerance, int> set );

        virtual void mod_part_hp_cur( const bodypart_id &id, int mod );
        void mod_part_hp_max( const bodypart_id &id, int mod );
        void mod_part_healed_total( const bodypart_id &id, int mod );
        void mod_part_damage_disinfected( const bodypart_id &id, int mod );
        void mod_part_damage_bandaged( const bodypart_id &id, int mod );
        void mod_part_wetness( const bodypart_id &id, int mod );
        void mod_part_temp_cur( const bodypart_id &id, units::temperature_delta mod );
        void mod_part_temp_conv( const bodypart_id &id, units::temperature_delta mod );
        void mod_part_frostbite_timer( const bodypart_id &id, int mod );

        void set_all_parts_temp_cur( units::temperature set );
        void set_all_parts_temp_conv( units::temperature set );
        void set_all_parts_wetness( int set );
        void set_all_parts_hp_cur( int set );
        void set_all_parts_hp_to_max();
        bool has_atleast_one_wet_part() const;
        bool is_part_at_max_hp( const bodypart_id &id ) const;

        virtual int get_speed_base() const;
        virtual int get_speed_bonus() const;
        virtual int get_block_bonus() const;
        virtual int get_bash_bonus() const;
        virtual int get_cut_bonus() const;
        virtual float get_dodge_base() const = 0;
        virtual float get_hit_base() const = 0;
        virtual float get_dodge_bonus() const;
        virtual float get_hit_bonus() const;
        virtual float get_bash_mult() const;
        virtual float get_cut_mult() const;
        virtual bool get_melee_quiet() const;
        virtual bool has_grab_break_tec() const = 0;
        virtual int get_throw_resist() const;

        pimpl<enchant_cache> enchantment_cache;
        virtual void mod_stat( const std::string &stat, float modifier );
        virtual void set_num_blocks_bonus( int nblocks );
        virtual void mod_num_blocks_bonus( int nblocks );
        virtual void mod_num_dodges_bonus( int ndodges );
        virtual void set_armor_res_bonus( int narm, const damage_type_id &dt );
        virtual void set_speed_base( int nspeed );
        virtual void set_speed_bonus( int nspeed );
        virtual void set_block_bonus( int nblock );
        virtual void set_bash_bonus( int nbash );
        virtual void set_cut_bonus( int ncut );
        virtual void mod_speed_bonus( int nspeed );
        virtual void mod_block_bonus( int nblock );
        virtual void mod_bash_bonus( int nbash );
        virtual void mod_cut_bonus( int ncut );
        virtual void mod_size_bonus( int nsize );
        virtual void set_dodge_bonus( float ndodge );
        virtual void set_hit_bonus( float nhit );
        virtual void mod_dodge_bonus( float ndodge );
        virtual void mod_hit_bonus( float nhit );
        virtual void set_bash_mult( float nbashmult );
        virtual void set_cut_mult( float ncutmult );
        virtual void set_melee_quiet( bool nquiet );
        virtual void set_throw_resist( int nthrowres );
        virtual units::mass weight_capacity() const;

        virtual const pathfinding_settings &get_pathfinding_settings() const = 0;
        virtual std::function<bool( const tripoint_bub_ms & )> get_path_avoid() const = 0;

        bool underwater;

        /// Conditional sidebar message helpers (avatar-only, NPC-only, player/NPC, or player/speech).
        virtual void add_msg_if_player( const std::string &/*msg*/ ) const {}
        virtual void add_msg_if_player( const game_message_params &/*params*/,
                                        const std::string &/*msg*/ ) const {}
        void add_msg_if_player( const translation &/*msg*/ ) const;
        void add_msg_if_player( const game_message_params &/*params*/, const translation &/*msg*/ ) const;
        template<typename ...Args> void add_msg_if_player( const char *const msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_player( const std::string &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_player( const translation &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_player( const game_message_params &params,
                const char *const msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_player( const game_message_params &params,
                const std::string &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_player( const game_message_params &params,
                const translation &msg, Args &&... args ) const;

        virtual void add_msg_if_npc( const std::string &/*msg*/ ) const {}
        virtual void add_msg_if_npc( const game_message_params &/*params*/,
                                     const std::string &/*msg*/ ) const {}
        void add_msg_if_npc( const translation &/*msg*/ ) const;
        void add_msg_if_npc( const game_message_params &/*params*/, const translation &/*msg*/ ) const;
        template<typename ...Args> void add_msg_if_npc( const char *const msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_npc( const std::string &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_npc( const translation &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_npc( const game_message_params &params,
                const char *const msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_npc( const game_message_params &params,
                const std::string &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_npc( const game_message_params &params,
                const translation &msg, Args &&... args ) const;

        virtual void add_msg_player_or_npc( const std::string &/*player_msg*/,
                                            const std::string &/*npc_msg*/ ) const {}
        virtual void add_msg_player_or_npc( const game_message_params &/*params*/,
                                            const std::string &/*player_msg*/, const std::string &/*npc_msg*/ ) const {}
        void add_msg_player_or_npc( const translation &/*player_msg*/,
                                    const translation &/*npc_msg*/ ) const;
        void add_msg_player_or_npc( const game_message_params &/*params*/,
                                    const translation &/*player_msg*/, const translation &/*npc_msg*/ ) const;
        template<typename ...Args> void add_msg_player_or_npc( const char *const player_msg,
                const char *const npc_msg, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_npc( const std::string &player_msg,
                const std::string &npc_msg, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_npc( const translation &player_msg,
                const translation &npc_msg, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_npc( const game_message_params &params,
                const char *const player_msg, const char *const npc_msg, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_npc( const game_message_params &params,
                const std::string &player_msg, const std::string &npc_msg, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_npc( const game_message_params &params,
                const translation &player_msg, const translation &npc_msg, const Args &... args ) const;

        virtual void add_msg_player_or_say( const std::string &/*player_msg*/,
                                            const std::string &/*npc_speech*/ ) const {}
        virtual void add_msg_player_or_say( const game_message_params &/*params*/,
                                            const std::string &/*player_msg*/, const std::string &/*npc_speech*/ ) const {}
        void add_msg_player_or_say( const translation &/*player_msg*/,
                                    const translation &/*npc_speech*/ ) const;
        void add_msg_player_or_say( const game_message_params &/*params*/,
                                    const translation &/*player_msg*/, const translation &/*npc_speech*/ ) const;
        template<typename ...Args> void add_msg_player_or_say( const char *const player_msg,
                const char *const npc_speech, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_say( const std::string &player_msg,
                const std::string &npc_speech, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_say( const translation &player_msg,
                const translation &npc_speech, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_say( const game_message_params &params,
                const char *const player_msg, const char *const npc_speech, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_say( const game_message_params &params,
                const std::string &player_msg, const std::string &npc_speech, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_say( const game_message_params &params,
                const translation &player_msg, const translation &npc_speech, const Args &... args ) const;

#endif // CATA_SRC_CREATURE_HDR_MEMBERS_H
