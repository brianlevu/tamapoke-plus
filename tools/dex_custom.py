# -*- coding: utf-8 -*-
"""Species that are NOT Pokemon: hand-made data for dex numbers after 1025.

Everything else in the dex comes from PokeAPI (fetch_pokeapi.py writes
dex_stats.py, dex_types.py and dex_learnsets.py) and its art from SpriteCollab
(pack_pmd.py). Neither knows these, so they live here and are merged by the
generators, which keeps them alive across a PokeAPI refetch:

  - dex_data.py appends CUSTOM_DEX to DEX, so DEX_COUNT, dex.h and every table
    sized by it include them;
  - gen_dex.py reads their stats and typing from here;
  - gen_moves.py reads their learnset from here;
  - fetch_pokeapi.py, gen_dex_data.py, pack_pmd.py and check_sprites.py skip
    them, because asking PokeAPI or SpriteCollab for #1026 can only fail;
  - their sprite comes from its own script (ELLO: tools/make_ello.py).

A custom species never hatches and is never met in the wild: gen_dex.py gives it
the rarity R_UNIQUE, which no egg or wild roll asks for. It is reached only by
the code that hands it over on purpose (ELLO: a brand-new save) or by evolving
(ELLOW, ELLOMEGA), through the same evolvesTo/level rule as every Pokemon.

APPEND ONLY. A dex number is positional in saved data (dexReg bits, speciesId,
every party record), so a custom species keeps its number forever.
"""

# num, slug, display, type accent key, evolvesTo, level -- the DEX row format
CUSTOM_DEX = [
    (1026, 'ello',     'ELLO',     'normal', 1027, 16),
    (1027, 'ellow',    'ELLOW',    'normal', 1028, 36),
    (1028, 'ellomega', 'ELLOMEGA', 'normal', 0, 0),
]

# num -> (hp, atk, def, spe, spa, spd), the BASE_STATS format. ELLO's 318 is
# the Gen 1 starters' budget (BULBASAUR 318, CHARMANDER 309, SQUIRTLE 314); the
# line then follows a starter line's totals (IVYSAUR 405, VENUSAUR 525) with
# ELLO's shape kept -- a sturdy round creature, bulk over speed -- scaled up.
CUSTOM_STATS = {
    1026: (60, 55, 60, 38, 45, 60),     # 318
    1027: (77, 70, 77, 48, 57, 76),     # 405
    1028: (100, 92, 100, 63, 75, 100),  # 530
}

# num -> (type1, type2), the dex_types.TYPES format
CUSTOM_TYPES = {
    1026: ('normal', None),
    1027: ('normal', None),
    1028: ('normal', None),
}

# num -> [(move slug, level)], the dex_learnsets.LEARNSETS format; level 0 = TM.
# A small Normal set in the same shape as a starter's: two moves at level 1,
# more as it grows, and two TMs gated by the usual tmLevelFor() rule. Every
# slug must already be in dex_moves.py (gen_moves.py fails loudly if not).
CUSTOM_LEARNSETS = {
    1026: [('rock-smash', 0), ('swords-dance', 0),
           ('tackle', 1), ('growl', 1), ('quick-attack', 7), ('fury-attack', 13),
           ('swift', 20), ('body-slam', 28), ('double-edge', 40)],
    # The bigger forms keep the same spine a little later, as a real line's
    # middle and final stages do, and add what a bigger body can carry.
    1027: [('rock-smash', 0), ('swords-dance', 0), ('hyper-beam', 0),
           ('tackle', 1), ('growl', 1), ('quick-attack', 1), ('fury-attack', 13),
           ('leer', 16), ('swift', 22), ('body-slam', 30), ('screech', 34),
           ('double-edge', 44)],
    1028: [('rock-smash', 0), ('swords-dance', 0),
           ('tackle', 1), ('growl', 1), ('quick-attack', 1), ('leer', 1),
           ('fury-attack', 13), ('swift', 22), ('body-slam', 30), ('screech', 34),
           ('recover', 36), ('double-edge', 44), ('hyper-beam', 55)],
}

DEX_ELLO = 1026
DEX_ELLOW = 1027
DEX_ELLOMEGA = 1028
CUSTOM_NUMS = frozenset(d[0] for d in CUSTOM_DEX)
