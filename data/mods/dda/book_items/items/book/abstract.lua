local ccb = require("ccb")
local content = ccb.content

do
    local book = content.Item {
        id = "book_nonf_tpl",
        name = ccb.content.text_without_extraction("Generic Nonfiction Book", "Generic Nonfiction Books"),
        description = ccb.content.text_without_extraction("Template for a manuscript purporting to be factual."),
        symbol = "?",
        looks_like = "story_book",
        color = "light_blue",
        abstract = true,
        variant_kind = "generic",
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 1200,
        fun = 0,
        chapters = 0,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_tpl",
        name = ccb.content.text_without_extraction("Generic Fiction Book", "Generic Fiction Books"),
        description = ccb.content.text_without_extraction("Template for a work of fiction."),
        symbol = "?",
        looks_like = "story_book",
        color = "light_cyan",
        abstract = true,
        variant_kind = "generic",
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 900,
        fun = 2,
        chapters = 16,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_hard_tpl",
        name = ccb.content.text_without_extraction("Generic Hard Bound Fiction Book", "Generic Hard Bound Fiction Books"),
        description = ccb.content.text_without_extraction("Template for hard bound book of fiction."),
        mass_milligrams = 1000000,
        volume_ml = 1100,
        longest_side_mm = 230,
        price_cents = 1999,
        price_postapoc_cents = 150,
        copy_from = "book_fict_tpl",
        abstract = true,
    }
    book:material("paper", 1)
    book:material("cardboard", 1)
    book:clear_melee_damage()
    book:melee_damage("bash", 2)
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_soft_tpl",
        name = ccb.content.text_without_extraction("paperback novel", "paperbacks"),
        description = ccb.content.text_without_extraction("An ordinary paperback book.  Or is it?  It is."),
        mass_milligrams = 425000,
        volume_ml = 662,
        longest_side_mm = 180,
        price_cents = 799,
        price_postapoc_cents = 150,
        copy_from = "book_fict_tpl",
        abstract = true,
    }
    book:material("paper", 1)
    book:clear_flags()
    book:clear_melee_damage()
    book:melee_damage("bash", 1)
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_soft_collection_tpl",
        name = ccb.content.text_without_extraction("paperback novel", "paperbacks"),
        description = ccb.content.text_without_extraction("Paperback fiction novel generic collection."),
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 900,
        fun = 2,
        chapters = 16,
        scannable = true,
        generic = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_hard_tpl",
        name = ccb.content.text_without_extraction("Nonfiction Book", "Nonfiction Books"),
        description = ccb.content.text_without_extraction("Template for hard bound nonfiction book."),
        mass_milligrams = 1000000,
        volume_ml = 1100,
        price_cents = 2950,
        price_postapoc_cents = 150,
        copy_from = "book_nonf_tpl",
        abstract = true,
    }
    book:material("paper", 1)
    book:material("cardboard", 1)
    book:clear_melee_damage()
    book:melee_damage("bash", 2)
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 1200,
        fun = 0,
        chapters = 18,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_soft_tpl",
        name = ccb.content.text_without_extraction("Nonfiction Paperback", "Nonfiction Paperbacks"),
        description = ccb.content.text_without_extraction("Template for a paperback nonfiction book."),
        mass_milligrams = 460000,
        volume_ml = 500,
        price_cents = 2790,
        price_postapoc_cents = 190,
        copy_from = "book_nonf_tpl",
        abstract = true,
    }
    book:material("paper", 1)
    book:clear_melee_damage()
    book:melee_damage("bash", 1)
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 1200,
        fun = 0,
        chapters = 18,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_soft_pulp_tpl",
        name = ccb.content.text_without_extraction("Generic Pulp Book", "Generic Pulp Books"),
        description = ccb.content.text_without_extraction("This is a template for pulp books.  Which really all ought to be paperbacks, right?"),
        looks_like = "novel_pulp",
        price_cents = 709,
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 900,
        fun = 2,
        chapters = 14,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_soft_scifi_tpl",
        name = ccb.content.text_without_extraction("Generic SciFi Book", "Generic SciFi Books"),
        description = ccb.content.text_without_extraction("This is a template for paperback scifi books."),
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 6,
        read_time_turns = 900,
        fun = 2,
        chapters = 24,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_hard_scifi_tpl",
        name = ccb.content.text_without_extraction("Generic SciFi Book", "Generic SciFi Books"),
        description = ccb.content.text_without_extraction("This is a template for a hard cover scifi book."),
        copy_from = "book_fict_hard_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 6,
        read_time_turns = 900,
        fun = 2,
        chapters = 24,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_hard_homemk_tpl",
        name = ccb.content.text_without_extraction("Homemaking Book", "Homemaking Books"),
        description = ccb.content.text_without_extraction("This is a template for books about homemaking, style, home decor, and home economics."),
        mass_milligrams = 1100000,
        price_postapoc_cents = 100,
        copy_from = "book_nonf_hard_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 1200,
        fun = 0,
        chapters = 20,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_hard_cook_tpl",
        name = ccb.content.text_without_extraction("Hardcover Cookbook", "Hardcover Cookbooks"),
        description = ccb.content.text_without_extraction("This is a template for books about cooking."),
        copy_from = "book_nonf_hard_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 1200,
        fun = 0,
        chapters = 18,
        scannable = true,
        skill = "cooking",
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_soft_cook_tpl",
        name = ccb.content.text_without_extraction("Softcover Cookbook", "Softcover Cookbooks"),
        description = ccb.content.text_without_extraction("This is a template for books about cooking."),
        copy_from = "book_nonf_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 1200,
        fun = 0,
        chapters = 18,
        scannable = true,
        skill = "cooking",
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_hard_dodge_tpl",
        name = ccb.content.text_without_extraction("dodge skillbook abstract", "dodge skillbook abstracts"),
        description = ccb.content.text_without_extraction("An ordinary book.  Or is it?  It is."),
        mass_milligrams = 600000,
        price_cents = 1000,
        price_postapoc_cents = 200,
        copy_from = "book_nonf_hard_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 600,
        fun = -1,
        chapters = 18,
        scannable = true,
        skill = "dodge",
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_hard_phil_tpl",
        name = ccb.content.text_without_extraction("Hardcover Philosophy", "Hardcover Philosophys"),
        description = ccb.content.text_without_extraction("This is a template for books about philosophy."),
        price_postapoc_cents = 100,
        price_cents = 3450,
        copy_from = "book_nonf_hard_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 8,
        read_time_turns = 2160,
        fun = 1,
        chapters = 18,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_soft_phil_tpl",
        name = ccb.content.text_without_extraction("Softcover Philosophy.", "Softcover Philosophy.s"),
        description = ccb.content.text_without_extraction("This is a template for paperbacks about philosophy."),
        price_postapoc_cents = 140,
        price_cents = 3190,
        copy_from = "book_nonf_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 8,
        read_time_turns = 2160,
        fun = 1,
        chapters = 18,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_pulp_newage_tpl",
        name = ccb.content.text_without_extraction("Generic New-Age Book", "Generic New-Age Books"),
        description = ccb.content.text_without_extraction("This is a template for pulp new-age books.  They're theoretically nonfiction."),
        mass_milligrams = 250000,
        price_cents = 3209,
        copy_from = "book_fict_soft_pulp_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 900,
        fun = 2,
        chapters = 8,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_hard_sports_tpl",
        name = ccb.content.text_without_extraction("Hardcover Nonfiction Sports Book", "Hardcover Nonfiction Sports Books"),
        description = ccb.content.text_without_extraction("This is a template."),
        copy_from = "book_nonf_hard_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 1200,
        fun = 1,
        chapters = 18,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_soft_sports_tpl",
        name = ccb.content.text_without_extraction("Softcover Nonfiction Sports Book.", "Softcover Nonfiction Sports Book.s"),
        description = ccb.content.text_without_extraction("This is a template."),
        copy_from = "book_nonf_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 1200,
        fun = 1,
        chapters = 18,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_hard_sports_tpl",
        name = ccb.content.text_without_extraction("Hardcover Fictional Sports Book", "Hardcover Fictional Sports Books"),
        description = ccb.content.text_without_extraction("This is a template."),
        copy_from = "book_fict_hard_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 900,
        fun = 2,
        chapters = 16,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_soft_sports_tpl",
        name = ccb.content.text_without_extraction("Softcover Fictional Sports Book.", "Softcover Fictional Sports Book.s"),
        description = ccb.content.text_without_extraction("This is a template."),
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 900,
        fun = 2,
        chapters = 16,
        scannable = true,
    }
    content.add(book)
end

do
    -- TODO fun should be conditional for this item
    local book = content.Item {
        id = "paperback_occult",
        name = ccb.content.text_without_extraction("template for mass produced books on esoteric subjects", "template for mass produced books on esoteric subjectss"),
        description = ccb.content.text_without_extraction("An ordinary paperback book.  Or is it?  Is that a glimmer of higher truth?"),
        mass_milligrams = 371000,
        volume_ml = 700,
        price_cents = 2950,
        price_postapoc_cents = 150,
        symbol = "?",
        looks_like = "story_book",
        color = "dark_gray",
        abstract = true,
        variant_kind = "generic",
    }
    book:material("paper", 1)
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 6,
        read_time_turns = 2100,
        fun = 1,
        chapters = 30,
        scannable = true,
    }
    content.add(book)
end

do
    -- these are books are tiny
    local book = content.Item {
        id = "paperback_romance_spb",
        name = ccb.content.text_without_extraction("Sweet Providence Romance Novel", "Sweet Providence Romance Novels"),
        description = ccb.content.text_without_extraction("Sweet Providence Books is a publisher of discount romance paperbacks easily recognized by their blue and yellow cover illustrations.  Despite the adult nature of their subject matter, the books tend to be under 250 pages of large print written in a vocabulary consistent with a 4th grade reading level."),
        mass_milligrams = 200000,
        volume_ml = 400,
        price_cents = 448,
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 660,
        fun = 2,
        chapters = 8,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "paperback_romance_lnl",
        name = ccb.content.text_without_extraction("Lorn and Loan Romance Novel", "Lorn and Loan Romance Novels"),
        description = ccb.content.text_without_extraction("Lorn and Loan Press marketed romance paperbacks to a variety of alt demographics, especially those with a penchant for eyeliner.  The books are billed as \"provocative,\" but words like \"malingering\" and \"turgid\" also come to mind."),
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 6,
        read_time_turns = 900,
        fun = 2,
        chapters = 16,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "paperback_romance_vanilla",
        name = ccb.content.text_without_extraction("Vanilla Romance Novel", "Vanilla Romance Novels"),
        description = ccb.content.text_without_extraction("Vanilla Media is a mainstream publisher providing romantic literature to everyday readers of taste.  These stories contain explicit details only in the odd chapters, and invariably end with a conventionally uplifting moral."),
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 900,
        fun = 2,
        chapters = 16,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "paperback_western_em",
        name = ccb.content.text_without_extraction("The Everyman Library", "The Everyman Librarys"),
        description = ccb.content.text_without_extraction("The Everyman Library is an imprint of Vanilla Media that publishes stories about private eyes, cowboys, quarterbacks, and mobsters."),
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 900,
        fun = 2,
        chapters = 16,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_soft_ya_vanilla",
        name = ccb.content.text_without_extraction("Tween Topics", "Tween Topicss"),
        description = ccb.content.text_without_extraction("Tween Topics is an imprint of Vanilla Media that publishes stories that appeal to the youth of today.  Or, failing that, the parents of said youth."),
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 900,
        fun = 2,
        chapters = 16,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_soft_ya_quiddity",
        name = ccb.content.text_without_extraction("Quiddity Books", "Quiddity Bookss"),
        description = ccb.content.text_without_extraction("Quiddity publishes books for young adults.  They offer stories about self-discovery, personal identity, and contemporary trends."),
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 900,
        fun = 2,
        chapters = 23,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_hard_ya_quiddity",
        name = ccb.content.text_without_extraction("Quiddity Books", "Quiddity Bookss"),
        description = ccb.content.text_without_extraction("Quiddity publishes books for young adults.  They offer stories about self-discovery, personal identity, and contemporary trends."),
        mass_milligrams = 500000,
        volume_ml = 1014,
        longest_side_mm = 220,
        copy_from = "book_fict_hard_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 900,
        fun = 2,
        chapters = 26,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_fict_soft_satire_tpl",
        name = ccb.content.text_without_extraction("Satire Template", "Satire Templates"),
        description = ccb.content.text_without_extraction("Template for mass produced satirical fiction."),
        price_cents = 1048,
        copy_from = "book_fict_soft_tpl",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 8,
        read_time_turns = 1200,
        fun = 2,
        chapters = 16,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_zine",
        name = ccb.content.text_without_extraction("Magazine Template", "Magazine Templates"),
        description = ccb.content.text_without_extraction("Template for magazine."),
        mass_milligrams = 60000,
        volume_ml = 250,
        price_cents = 400,
        price_postapoc_cents = 100,
        symbol = "?",
        color = "pink",
        abstract = true,
        variant_kind = "generic",
    }
    book:material("paper", 1)
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 4,
        read_time_turns = 480,
        fun = 1,
        chapters = 0,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_zine_news_tpl",
        name = ccb.content.text_without_extraction("News Magazine Template", "News Magazine Templates"),
        description = ccb.content.text_without_extraction("Template for news magazine."),
        looks_like = "flyer",
        copy_from = "book_nonf_zine",
        abstract = true,
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 660,
        fun = 1,
        chapters = 0,
        scannable = true,
    }
    content.add(book)
end

do
    -- this is the original version of book_nonf_zine
    local book = content.Item {
        id = "book_magazine",
        name = ccb.content.text_without_extraction("readable magazine", "readable magazines"),
        mass_milligrams = 70000,
        volume_ml = 250,
        symbol = "?",
        color = "pink",
        abstract = true,
        variant_kind = "generic",
    }
    book:material("paper", 1)
    book:book {
        required_level = 0,
        maximum_level = 1,
        intelligence = 5,
        read_time_turns = 480,
        fun = 1,
        chapters = 0,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_antho_tpl",
        name = ccb.content.text_without_extraction("Generic Anthology Book", "Generic Anthology Books"),
        description = ccb.content.text_without_extraction("Template for a collection of stories."),
        price_cents = 1699,
        price_postapoc_cents = 100,
        symbol = "?",
        looks_like = "story_book",
        color = "yellow",
        abstract = true,
        variant_kind = "generic",
    }
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 5,
        read_time_turns = 900,
        fun = 2,
        chapters = 16,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "book_martial",
        category = "ma_manuals",
        name = ccb.content.text_without_extraction("martial art manual", "martial art manuals"),
        mass_milligrams = 150000,
        volume_ml = 250,
        price_cents = 20000,
        symbol = "?",
        color = "green",
        looks_like = "manual_gun",
        abstract = true,
        variant_kind = "generic",
    }
    book:material("paper", 1)
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 9,
        read_time_turns = 600,
        fun = 0,
        chapters = 0,
        scannable = true,
    }
    book:clear_use_actions()
    book:martial_arts_manual()
    content.add(book)
end

do
    local book = content.Item {
        id = "book_nonf_hard_arch_tpl",
        category = "manuals",
        name = ccb.content.text_without_extraction("archery skill training abstract", "archery skill training abstracts"),
        description = ccb.content.text_without_extraction("Template for heavy books that confer archery skill training."),
        mass_milligrams = 1454000,
        volume_ml = 1250,
        price_cents = 2000,
        price_postapoc_cents = 500,
        symbol = "?",
        looks_like = "story_book",
        color = "green",
        abstract = true,
        variant_kind = "generic",
    }
    book:material("paper", 1)
    book:material("cardboard", 1)
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 7,
        read_time_turns = 1200,
        fun = 0,
        chapters = 0,
        scannable = true,
        skill = "archery",
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "holybook_abstract",
        name = ccb.content.text_without_extraction("holybook abstract", "holybook abstracts"),
        description = ccb.content.text_without_extraction("Theoretically this isn't a book at all."),
        price_cents = 550,
        price_postapoc_cents = 50,
        symbol = "?",
        looks_like = "story_book",
        color = "dark_gray",
        abstract = true,
        variant_kind = "generic",
    }
    book:material("paper", 1)
    book:material("cardboard", 1)
    book:clear_flags()
    book:flag("INSPIRATIONAL")
    book:book {
        required_level = 0,
        maximum_level = 0,
        intelligence = 8,
        read_time_turns = 600,
        fun = 1,
        chapters = 0,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "exodii_blueprint",
        name = ccb.content.text_without_extraction("Exodii blueprint abstract", "Exodii blueprint abstracts"),
        category = "manuals",
        mass_milligrams = 100000,
        volume_ml = 200,
        price_cents = 6000,
        price_postapoc_cents = 6000,
        symbol = "?",
        looks_like = "paper",
        abstract = true,
        variant_kind = "generic",
    }
    book:material("paper", 1)
    book:book {
        required_level = 4,
        maximum_level = 0,
        intelligence = 8,
        read_time_turns = 1800,
        fun = 0,
        chapters = 0,
        scannable = true,
    }
    content.add(book)
end

do
    local book = content.Item {
        id = "schematics_generic",
        category = "manuals",
        name = ccb.content.text_without_extraction("schematics", "schematics"),
        description = ccb.content.text_without_extraction("Seeing this is a bug."),
        mass_milligrams = 30000,
        volume_ml = 250,
        price_cents = 100000,
        price_postapoc_cents = 750,
        symbol = "ç",
        color = "blue",
        abstract = true,
        variant_kind = "generic",
    }
    book:material("paper", 1)
    book:book {
        required_level = 7,
        maximum_level = 7,
        intelligence = 8,
        read_time_turns = 3300,
        fun = 0,
        chapters = 0,
        scannable = true,
        skill = "electronics",
    }
    content.add(book)
end
