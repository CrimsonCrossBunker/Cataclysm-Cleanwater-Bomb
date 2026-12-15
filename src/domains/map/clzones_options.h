#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_CLZONES_OPTIONS_H
#define CATA_SRC_DOMAINS_MAP_CLZONES_OPTIONS_H

class zone_type
{
    private:
        friend class cata::lua_platform::content_transaction;
        friend class cata::lua_platform::presentation_content_transaction;
        translation name_;
        translation desc_;
        field_type_str_id field_;
    public:

        zone_type_id id;
        std::vector<std::pair<zone_type_id, mod_id>> src;
        bool was_loaded = false;

        zone_type() = default;
        explicit zone_type( const translation &name, const translation &desc,
                            const field_type_str_id &field ) : name_( name ),
            desc_( desc ), field_( field ) {}

        std::string name() const;
        std::string desc() const;
        field_type_str_id get_field() const;

        bool can_be_personal = false;
        bool hidden = false;

        static void load_zones( const JsonObject &jo, const std::string &src );
        static void finalize_all();
        static void reset();
        static std::uint64_t revision() noexcept;
        void load( const JsonObject &jo, std::string_view );
        /**
         * All zone types in the game.
         */
        static const std::vector<zone_type> &get_all();
        bool is_valid() const;
};

enum class zone_options_kind {
    none,
    plot,
    blueprint,
    loot,
    unload,
    study,
    ignorable,
};

class zone_options
{
    public:
        virtual ~zone_options() = default;

        /* create valid instance for zone type */
        static shared_ptr_fast<zone_options> create( const zone_type_id &type );

        /* checks if options is correct base / derived class for zone type */
        static bool is_valid( const zone_type_id &type, const zone_options &options );

        virtual zone_options_kind options_kind() const {
            return zone_options_kind::none;
        }

        virtual bool validate_edit_json( const zone_type_id &/*type*/, const JsonObject &/*jo*/,
                                         std::set<std::string> &/*strings*/,
                                         std::set<std::string> &/*booleans*/,
                                         std::set<std::string> &/*extra*/ ) const {
            return true;
        }

        virtual std::string get_mark_value() const {
            return "";
        }
        virtual void set_mark_value( const std::string & ) {}

        virtual itype_id get_plot_seed() const {
            return itype_id::NULL_ID();
        }
        virtual itype_id get_plot_fertilizer() const {
            return itype_id::NULL_ID();
        }

        virtual construction_id get_blueprint_index() const {
            return construction_id();
        }

        virtual bool get_ignore_contents() const {
            return false;
        }

        virtual bool unload_mods() const {
            return false;
        }
        virtual bool unload_molle() const {
            return false;
        }
        virtual bool unload_sparse_only() const {
            return false;
        }
        virtual int unload_sparse_threshold() const {
            return 20;
        }
        virtual bool unload_always() const {
            return false;
        }

        // Missing preference means all skills; an explicitly empty choice means none.
        virtual const std::set<skill_id> *get_skill_preferences( const Character & ) const {
            return nullptr;
        }

        /* derived classes must always return true */
        virtual bool has_options() const {
            return false;
        }

        /* query only necessary options at zone creation, one by one
         * returns true if successful, returns false if fails or canceled */
        virtual bool query_at_creation( zone_manager &/*mgr*/, Character &/*player_character*/ ) {
            return true;
        }

        /* query options, first uilist should allow to pick an option to edit (if more than one)
         * returns true if something is changed, otherwise returns false */
        virtual bool query( zone_manager &/*mgr*/, Character &/*player_character*/ ) {
            return false;
        }

        /* suggest a name for the zone, depending on options */
        virtual std::string get_zone_name_suggestion() const {
            return "";
        }

        /* vector of pairs of each option's description and value */
        virtual std::vector<std::pair<std::string, std::string>> get_descriptions() const {
            return std::vector<std::pair<std::string, std::string>>();
        }

        virtual void serialize( JsonOut & ) const {}
        virtual void deserialize( const JsonObject & ) {}
};

// mark option interface
class mark_option
{
    public:
        virtual ~mark_option() = default;

        virtual std::string get_mark() const = 0;
};

class plot_options : public zone_options, public mark_option
{
    private:
        itype_id mark;
        itype_id seed;
        itype_id fertilizer;

        enum query_seed_result {
            canceled,
            successful,
            changed,
        };

        query_seed_result query_seed( zone_manager &mgr, Character &player_character );
        bool query_fertilizer( Character &player_character );

    public:
        zone_options_kind options_kind() const override {
            return zone_options_kind::plot;
        }
        bool validate_edit_json( const zone_type_id &type, const JsonObject &jo,
                                 std::set<std::string> &strings,
                                 std::set<std::string> &booleans,
                                 std::set<std::string> &extra ) const override;
        std::string get_mark() const override {
            return mark.str();
        }
        itype_id get_seed() const {
            return seed;
        }
        itype_id get_fertilizer() const {
            return fertilizer;
        }
        itype_id get_plot_seed() const override {
            return seed;
        }
        itype_id get_plot_fertilizer() const override {
            return fertilizer;
        }

        bool has_options() const override {
            return true;
        }

        bool query_at_creation( zone_manager &mgr, Character &player_character ) override;
        bool query( zone_manager &mgr, Character &player_character ) override;

        std::string get_zone_name_suggestion() const override;

        std::vector<std::pair<std::string, std::string>> get_descriptions() const override;

        void serialize( JsonOut &json ) const override;
        void deserialize( const JsonObject &jo_zone ) override;
};

class blueprint_options :
    public zone_options, public mark_option
{
    private:
        // furn/ter id as string.
        std::string mark;
        construction_group_str_id group = construction_group_str_id::NULL_ID();
        construction_id index;

        enum query_con_result {
            canceled,
            successful,
            changed,
        };

        query_con_result query_con();

    public:
        blueprint_options() = default;
        blueprint_options( std::string mark, construction_group_str_id const &group,
                           construction_id const &index )
            : mark( std::move( mark ) ), group( group ), index( index ) {
        }

        zone_options_kind options_kind() const override {
            return zone_options_kind::blueprint;
        }
        bool validate_edit_json( const zone_type_id &type, const JsonObject &jo,
                                 std::set<std::string> &strings,
                                 std::set<std::string> &booleans,
                                 std::set<std::string> &extra ) const override;
        std::string get_mark() const override {
            return mark;
        }
        construction_id get_index() const {
            return index;
        }
        construction_id get_blueprint_index() const override {
            return index;
        }

        bool has_options() const override {
            return true;
        }

        construction_id get_final_construction(
            const std::vector<construction> &list_constructions,
            const construction_id &idx,
            std::set<construction_id> &skip_index );

        bool query_at_creation( zone_manager &mgr, Character &player_character ) override;
        bool query( zone_manager &mgr, Character &player_character ) override;

        std::string get_zone_name_suggestion() const override;

        std::vector<std::pair<std::string, std::string>> get_descriptions() const override;

        void serialize( JsonOut &json ) const override;
        void deserialize( const JsonObject &jo_zone ) override;
};

class ignorable_options : public zone_options
{
    private:
        bool ignore_contents;

        enum query_ignorable_result {
            canceled,
            successful,
            changed,
        };

        query_ignorable_result query_ignorable( ccb::sim::WorldRuntime *world );

    public:
        zone_options_kind options_kind() const override {
            return zone_options_kind::ignorable;
        }
        bool validate_edit_json( const zone_type_id &type, const JsonObject &jo,
                                 std::set<std::string> &strings,
                                 std::set<std::string> &booleans,
                                 std::set<std::string> &extra ) const override;
        bool get_ignore_contents() const override {
            return ignore_contents;
        }
        bool has_options() const override {
            return true;
        }

        bool query_at_creation( zone_manager &mgr, Character &player_character ) override;
        bool query( zone_manager &mgr, Character &player_character ) override;

        std::vector<std::pair<std::string, std::string>> get_descriptions() const override;

        void serialize( JsonOut &json ) const override;
        void deserialize( const JsonObject &jo_zone ) override;

};

class loot_options : public zone_options, public mark_option
{
    private:
        // basic item filter.
        std::string mark;

        enum query_loot_result {
            canceled,
            successful,
            changed,
        };

        query_loot_result query_loot( ccb::sim::WorldRuntime *world );

    public:
        zone_options_kind options_kind() const override {
            return zone_options_kind::loot;
        }
        bool validate_edit_json( const zone_type_id &type, const JsonObject &jo,
                                 std::set<std::string> &strings,
                                 std::set<std::string> &booleans,
                                 std::set<std::string> &extra ) const override;
        std::string get_mark() const override {
            return mark;
        }
        std::string get_mark_value() const override {
            return mark;
        }

        void set_mark( std::string const &nmark ) {
            mark = nmark;
        }
        void set_mark_value( const std::string &nmark ) override {
            mark = nmark;
        }

        bool has_options() const override {
            return true;
        }

        bool query_at_creation( zone_manager &mgr, Character &player_character ) override;
        bool query( zone_manager &mgr, Character &player_character ) override;

        std::string get_zone_name_suggestion() const override;

        std::vector<std::pair<std::string, std::string>> get_descriptions() const override;

        void serialize( JsonOut &json ) const override;
        void deserialize( const JsonObject &jo_zone ) override;
};

class unload_options : public zone_options, public mark_option
{
    private:
        // what to unload
        std::string mark;
        bool mods;
        bool molle;
        bool sparse_only;
        int sparse_threshold = 20;
        bool always_unload;

        enum query_unload_result {
            canceled,
            successful,
            changed,
        };

        query_unload_result query_unload( ccb::sim::WorldRuntime *world );

    public:
        zone_options_kind options_kind() const override {
            return zone_options_kind::unload;
        }
        bool validate_edit_json( const zone_type_id &type, const JsonObject &jo,
                                 std::set<std::string> &strings,
                                 std::set<std::string> &booleans,
                                 std::set<std::string> &extra ) const override;
        std::string get_mark() const override {
            return mark;
        }

        bool unload_mods() const override {
            return mods;
        }

        bool unload_molle() const override {
            return molle;
        }

        bool unload_sparse_only() const override {
            return sparse_only;
        }

        int unload_sparse_threshold() const override {
            return sparse_threshold;
        }

        bool unload_always() const override {
            return always_unload;
        }

        void set_mark( std::string const &nmark ) {
            mark = nmark;
        }

        bool has_options() const override {
            return true;
        }

        bool query_at_creation( zone_manager &mgr, Character &player_character ) override;
        bool query( zone_manager &mgr, Character &player_character ) override;

        std::string get_zone_name_suggestion() const override;

        std::vector<std::pair<std::string, std::string>> get_descriptions() const override;

        void serialize( JsonOut &json ) const override;
        void deserialize( const JsonObject &jo_zone ) override;
};

class study_zone_options : public zone_options
{
    private:
        // Name keys are read for old saves only. New choices use stable player/NPC identities.
        std::map<std::string, std::set<skill_id>> npc_skill_preferences;
        std::map<std::string, std::set<skill_id>> character_skill_preferences;

        enum query_study_result {
            canceled,
            successful,
            changed,
        };

        query_study_result query_study_skills();

    public:
        zone_options_kind options_kind() const override {
            return zone_options_kind::study;
        }
        bool validate_edit_json( const zone_type_id &type, const JsonObject &jo,
                                 std::set<std::string> &strings,
                                 std::set<std::string> &booleans,
                                 std::set<std::string> &extra ) const override;
        static std::string preference_key( const Character &who );
        // Missing preference means all skills; an explicitly empty choice means none.
        const std::set<skill_id> *get_skill_preferences( const Character &who ) const override;
        void set_skill_preferences( const Character &who, const std::set<skill_id> &skills );

        bool has_options() const override {
            return true;
        }

        bool query_at_creation( zone_manager &mgr, Character &player_character ) override;
        bool query( zone_manager &mgr, Character &player_character ) override;

        std::string get_zone_name_suggestion() const override;

        std::vector<std::pair<std::string, std::string>> get_descriptions() const override;

        void serialize( JsonOut &json ) const override;
        void deserialize( const JsonObject &jo_zone ) override;
};

#endif // CATA_SRC_DOMAINS_MAP_CLZONES_OPTIONS_H
