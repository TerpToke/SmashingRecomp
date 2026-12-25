#!/usr/bin/env python3
"""Write launcher/assets/disc_index.txt: what is where on the disc, for the launcher's Field Guide.

  python3 tools/disc_index.py <folder with your own SLUS_011.28 and GAME.BAF>

The places come from the disc's own tables; the names below are ours. The index
holds names and numbers only, never data from the disc: the launcher reads each
thing from the player's own disc when they look at it (recomp-ui
launcher_disc_index.h has the format). Anything in GAME.BAF that this has no
name for stops it, so nothing is left out without a word.
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / 'launcher/assets/disc_index.txt'
EXE_BASE, EXE_HEADER = 0x80010000, 0x800
FILE_TABLE = 0x80064854   # name, first sector, size of every file in GAME.BAF
LEVEL_TABLE = 0x8006176C  # 20 bytes a level: +4 its .ROM's file number, +8 its name
LEVELS = 46
VIEW, LAYER = 6, 3        # kinds of record in a .ROM
LAYER_HEAD = 1076         # a layer's record, before what we don't read of it
PALETTE = 24              # where a view's palette is in its record

# Every movie: its file, the second its picture comes from, name, about it.
MOVIES = [
    ('Opening', [
        ('MAT', 9, 'Mattel', 'One of the four logos the game opens with.'),
        ('NIC', 5, 'Nickelodeon', ''),
        ('CSU', 5, 'Klasky Csupo', ''),
        ('KNO', 8, 'KnowWonder', 'The studio that made the game.'),
        ('INTRO', 24, 'The Thornberrys', 'Eliza introduces the family, and the world tour ahead of them.'),
    ]),
    ('Kenya', [
        ('SAV', 25, 'Arriving in Kenya', 'The start of Savannah Snarl.'),
        ('BAM', 20, 'Kitala Gets Sick', 'Too much charcoal. Darwin goes on alone, into Bamboo Baffle.'),
        ('BON', 40, 'The Herd', 'Kitala is home, and Nigel gets his bongos on film.'),
    ]),
    ('Tasmania', [
        ('STA', 40, 'Arriving in Tasmania', 'Nigel tells of the Tasmanian tiger. Next: In a Stalactite Spot.'),
        ('COV', 12, 'The Devils', 'Eliza meets the Tasmanian devils, and they talk backward. Next: Cover Your Tracks.'),
        ('TIG', 45, 'The Tasmanian Tiger', 'How Tasmania ends.'),
    ]),
    ('Iceland', [
        ('GUL', 12, 'Arriving in Iceland', "Debbie finds a reason to love foxes. Next: Don't Be Gull-able."),
        ('GEY', 30, 'The Arctic Fox', 'The way to Debbie leads through the geysers. Next: Geyser Golf.'),
        ('FOX', 14, 'Debbie Comes Down', 'How Iceland ends.'),
    ]),
    ('Egypt', [
        ('NIL', 10, 'Arriving in Egypt', 'The start of After the Nile Crocodile.'),
        ('JIN', 6, 'Into the Sphinx', 'Donnie runs off, and Sphinx Jinx begins.'),
        ('LIO', 8, 'Donnie Is Back', 'How Egypt ends.'),
    ]),
    ('Colombia', [
        ('VIN', 25, 'Arriving in Colombia', 'The start of Another Vine Mess.'),
        ('GRI', 12, 'Swamp Hogs', 'Capybaras, and Darwin has to cross. Next: Grin and Capybara It.'),
        ('TAM', 25, 'The Tamarins', 'How Colombia ends.'),
    ]),
    ('Belize', [
        ('WAL', 25, 'Arriving in Belize', 'The start of The Nightwalkers.'),
        ('MON', 14, 'After the Ruins', 'Next: Monkey Tales.'),
        ('TAP', 10, 'The Tapir', 'How Belize ends.'),
    ]),
    ('Canada', [
        ('WIL', 25, 'Arriving on Vancouver Island', 'The start of Wild Things.'),
        ('RAV', 20, 'The Ravens', 'Next: Raven Lunatics.'),
        ('MAR', 25, 'The Totem Pole', 'How Vancouver Island ends.'),
    ]),
    ('The end', [('CREDITS', 20, 'Credits', 'Everyone who made it.')]),
]

# Every model file, by what it is. One name, or a name and something about it.
MODELS = [
    ('Eliza', {
        'ELIZA': ('Standing Eliza', 'The file simply called ELIZA.'),
        'EL_SAV1': ('Savannah Snarl, Part 1', 'Each part of a level has an Eliza of its own, with only the moves it needs.'),
        'EL_SAV2': 'Savannah Snarl, Part 2', 'EL_SAV3': 'Savannah Snarl, Part 3',
        'EL_COV': 'Cover Your Tracks', 'EL_VIN': 'Another Vine Mess', 'EL_WAL': 'The Nightwalkers', 'EL_RAV': 'Raven Lunatics',
        'ARCTIC_ELIZA': ('Geyser Golf', 'Dressed for Iceland, with a stick for a club.'),
        'NIL_ELIZA': ('Riding Eliza', 'Eliza alone, as she once rode the lion of the Nile.'),
        'BEAR': ('"Bear"', 'The disc calls this file BEAR. It is Eliza.'),
        'SQUIRREL': ('"Squirrel"', 'The disc calls this file SQUIRREL. It is Eliza too.'),
        'JON': ('"Jon"', 'The disc calls this file JON. Also Eliza.'),
    }),
    ('Darwin and Donnie', {
        'DA_BAMB': ('Darwin, Bamboo Baffle', ''), 'DA_GRIA': 'Darwin, Capybaras', 'DA_STA': 'Darwin, Stalactites',
        'DONNIE': ('Donnie', 'From Monkey Tales and Sphinx Jinx.'), 'WDONNIE': ('Donnie, Wild Things', 'With all of his dance steps.'),
    }),
    ('The family', {
        'NIGEL': 'Nigel', 'MARIANNE': 'Marianne', 'DEBBIE': 'Debbie', 'ARCTIC_DEBBIE': 'Debbie in Iceland',
    }),
    ('Everyone else', {
        'KIP': ('Kip', 'The poacher in charge.'), 'NEIL': ('Biederman', "Kip's henchman. The disc calls him NEIL."),
        'PEBBLES': ('"Pebbles"', 'The name the disc has for her.'), 'NIGHT_WALKER': 'Night Walker',
    }),
    ('Kenya', {
        'BONGO': ('Kitala', 'A lost young bongo. The file is just called BONGO.'), 'BONGO_MALE': 'Bongo', 'BONGO_FEMALE': 'Female Bongo',
        'ZEBRA': 'Zebra', 'SAV': 'Wild Dog', 'BAM': 'Wild Dog, Bamboo Baffle', 'GO_AWAY_BIRD': 'Go-away Bird',
    }),
    ('Tasmania', {'TIGER': 'Tasmanian Tiger', 'TASMANIAN_DEVIL': 'Tasmanian Devil', 'EAGLE': 'Eagle', 'BAT': 'Bat'}),
    ('Iceland', {'FOX': 'Arctic Fox', 'SEA_BIRD': 'Seagull', 'RABBIT': 'Rabbit', 'CLIFF_BIRD': ('Red Bird', 'The disc calls it the cliff bird.')}),
    ('Egypt', {
        'LION': ('Nile Lion and Eliza', 'The two of them are one model.'), 'LIONMENU': 'Nile Lion', 'CROCODILE': 'Crocodile',
        'VULTURE': 'Vulture', 'TURTLE': 'Softshell Turtle', 'BEATLE': 'Beetle',
    }),
    ('Colombia', {
        'CAPYBARA': 'Capybara', 'TAMARIN1': 'Tamarin', 'TAMARIN2': 'Smaller Tamarin', 'MARGAY': 'Margay', 'BOA_CONSTRICTOR': 'Boa',
        'FROG': 'Green Frog', 'FROG2': 'Orange Frog', 'BFLY': 'Butterfly',
    }),
    ('Belize', {
        'HOWLER': 'Howler Monkey', 'KINKAJOUS': 'Kinkajou', 'TAPIR': 'Tapir', 'TAPIRBABY': 'Young Tapir',
        'MONKEY': ('Monkey', 'Not a model but a flip book: 208 little drawings on a flat card.'),
    }),
    ('Vancouver Island', {'WRAVEN': 'Raven, Wild Things', 'RAVEN': 'Raven', 'MARMOT': 'Marmot', 'FISH': 'Fish'}),
    ('Things from the levels', {
        'COAL': 'Charcoal', 'BAMBOO': 'Bamboo', 'FIG': 'Fig', 'EF_SAVA': 'Tall Grass', 'EF_SAVB': 'Tall Grass Too',
        'P_BONGO': ('P_BONGO', "What this is, we don't know. That is its name on the disc."), 'PAW_PRINTS': 'Paw Prints', 'WHISTLE': 'Whistle',
        'ROCKSFALLING': 'Falling Rocks', 'GOLFBALL': 'Golf Ball', 'GOLFGEYSER': 'Golf Geyser', 'ICE_BERG': 'Ice Floe', 'LOG': 'Log',
        'BANANA': 'Banana', 'FRUIT': 'Fruit', 'FRUIT_DARWIN': "Darwin's Fruit", 'GRIBUSH': 'Bush', 'VINESAP': 'Vine Sap', 'VINEDROP': 'Water Drop',
        'VINEGLOW': 'Vine Glow', 'VINESAPICON': 'Vine Sap Icon', 'GEM_RED': 'Red Gem', 'GEM_GREEN': 'Green Gem', 'SHELL_POWER': 'Turtle Shell',
        'SPLASHELIZA': "Eliza's Splash", 'SPLASHFISH': 'Fish Splash', 'SPLASHLION': "Lion's Splash",
        'MUSIC_GAUGE': 'Music Gauge', 'WTHUD': ('Wild Things Tracks', 'The prints that tell Donnie which step comes next.'),
    }),
    ('Inside the Sphinx', {
        'MUMMY': 'Sarcophagus', 'SPHINX_STAFF': 'Staff', 'SPHINX_THRONE': 'Throne', 'SPHINX_THRONE_DOOR': 'Throne Room Door',
        'SPHINX_DOOR': 'Door', 'SPHINX_BIG_DOOR': 'Big Door', 'SPHINX_WEIGHT': 'Weight', 'SPHINX_LIGHT_01': 'Gold Light',
        'SPHINX_LIGHT_02': 'Green Light', 'BALL': 'Rolling Ball', 'FLOOR_PLATE': 'Floor Plate', 'FLOOR_PLATE_BUG': 'Beetle Plate',
        'FLOOR_PLATE_EYE': 'Eye Plate', 'FLOOR_PLATE_FISH': 'Fish Plate', 'FLOOR_PLATE_MAN': 'Figure Plate',
    }),
    ('Signs and menus', {
        'KEN': 'Kenya Signs', 'AUS': 'Tasmania Signs', 'ICE': 'Iceland Signs', 'EGY': 'Egypt Signs', 'COL': 'Colombia Signs', 'BEL': 'Belize Signs',
        'CAN': 'Vancouver Island Signs', 'LEV': 'Country Signs', 'PASSWORD': ('Password Letters', 'The whole alphabet, a move each.'),
        'ARROW': 'Arrow', 'PIN': 'Map Pin', 'PICTURE': 'Postcard',
    }),
]

# Where each level belongs: a heading, and what its views are called.
PLACES = [
    ('Kenya: Savannah Snarl', [('SAVA', 'Part 1'), ('SAVB', 'Part 2'), ('SAVC', 'Part 3')]),
    ('Kenya: Bamboo Baffle', [('BAMA', 'Part 1'), ('BAMB', 'Part 2')]),
    ('Tasmania: In a Stalactite Spot', [('STAA', 'View')]),
    ('Tasmania: Cover Your Tracks', [('COVA', 'Part 1'), ('COVB', 'Part 2')]),
    ("Iceland: Don't Be Gull-able", [('GULA', 'View')]),
    ('Iceland: Geyser Golf', [(f'GEY{c}', f'Hole {i + 1}') for i, c in enumerate('ABCDEFGHI')]),
    ('Egypt: After the Nile Crocodile', [('NILA', 'View')]),
    ('Egypt: Sphinx Jinx', [(f'JIN{c}', f'Room {i + 1}') for i, c in enumerate('ABCDEFG')]),
    ('Colombia: Another Vine Mess', [('VINA', 'View')]),
    ('Colombia: Grin and Capybara It', [('GRIA', 'View')]),
    ('Belize: The Nightwalkers', [('WALA', 'Part 1'), ('WALB', 'Part 2')]),
    ('Belize: Monkey Tales', [('MONA', 'View')]),
    ('Vancouver Island: Wild Things', [('DANA', 'View')]),
    ('Vancouver Island: Raven Lunatics', [('RAVA', 'View')]),
    ('The crossroads nobody visits', [('MENU', 'View')]),
    ('Golf test levels', [('GEYX', 'Test grid'), ('GEYZ', 'Rough hole')]),
    ('Country maps', [('KEN', 'Kenya'), ('AUS', 'Tasmania'), ('ICE', 'Iceland'), ('EGY', 'Egypt'), ('COL', 'Colombia'), ('BEL', 'Belize'),
                      ('CAN', 'Vancouver Island')]),
    ('The Comvee and the menus', [('COMV', ''), ('EXT', ''), ('TITL', '')]),
    ('Postcards', []),
    ('Cards for winning and losing', []),
]
# Views with a name of their own: (heading, name).
MENUS, CARDS, POST = PLACES[-3][0], PLACES[-1][0], PLACES[-2][0]
VIEWS = {
    ('COMV', 1): (MENUS, 'Game Select'), ('COMV', 2): (MENUS, 'The Comvee'), ('COMV', 3): (MENUS, 'Postcard Wall'),
    ('COMV', 4): (MENUS, 'World Map'), ('COMV', 5): (MENUS, 'Options'),
    ('EXT', 1): (MENUS, 'Title, New Game'), ('EXT', 2): (MENUS, 'Title, Load Game'), ('EXT', 3): (MENUS, 'Title, Password'),
    ('EXT', 4): (MENUS, 'Password'), ('TITL', 1): (MENUS, 'Legal Screen'), ('TITL', 2): (MENUS, 'The End'),
    ('JING', 6): (CARDS, 'We Win! (Donnie)'), ('NILA', 6): (CARDS, 'We Win! (Eliza)'), ('NILA', 5): (CARDS, 'Start Over! (Nile)'),
    ('RAVA', 5): (CARDS, 'Start Over! (Raven)'), ('SAVA', 5): (CARDS, 'Start Over! (Savannah)'),
}
for number, chapter in enumerate(['The Nightwalkers', 'Another Vine Mess', 'After the Nile Crocodile', "Don't Be Gull-able", 'Savannah Snarl',
                                  'In a Stalactite Spot', 'Wild Things', 'Monkey Tales', 'Grin and Capybara It', 'Sphinx Jinx', 'Geyser Golf',
                                  'Bamboo Baffle', 'Cover Your Tracks', 'Raven Lunatics']):
    VIEWS[('COMV', 6 + number)] = (POST, chapter)

# Every tune: its file, the bank it plays on, name, about it.
TUNES = [
    ('Kenya', [('SAVA', 'SAVA_MID', 'Savannah Snarl', ''), ('BAM', 'BAM_MID', 'Bamboo Baffle', '')]),
    ('Tasmania', [('STA', 'STA_MID', 'In a Stalactite Spot', ''), ('COV', 'COV_MID', 'Cover Your Tracks', '')]),
    ('Iceland', [('GUL', 'GUL_MID', "Don't Be Gull-able", ''), ('GEY', 'GEY_MID', 'Geyser Golf', '')]),
    ('Egypt', [('NIL', 'NIL_MID', 'After the Nile Crocodile', ''), ('JIN', 'JIN_MID', 'Sphinx Jinx', '')]),
    ('Colombia', [('VIN', 'VIN_MID', 'Another Vine Mess', ''), ('GRI', 'GRI_MID', 'Grin and Capybara It', '')]),
    ('Belize', [('WAL', 'WAL_MID', 'The Nightwalkers', ''), ('WALB', 'WAL_MID', 'The Nightwalkers, Take Two', 'Filed as WALB, on the same instruments.'),
                ('MON', 'MON_MID', 'Monkey Tales', '')]),
    ('Vancouver Island', [('WT120', 'WT120', 'Wild Things', "The disc files it as WT120."), ('RAV', 'RAV_MID', 'Raven Lunatics', '')]),
    ('Menus', [('COM', 'COM_MID', 'The Comvee', ''), ('TITL', 'TITL_MID', 'Title Tune', 'Filed with the title screen. We found nothing that plays it there.')]),
    ('Seven animals, one drum', [
        ('BONGO', 'BONGO_M', 'Bongo', 'All seven are the same bongo drums, filed under the seven animals who wait for you.'),
        ('TIG', 'TIG_MID', 'Tasmanian Tiger', ''), ('FOX', 'FOX_MID', 'Arctic Fox', ''), ('LIO', 'LIO_MID', 'Lion', ''),
        ('TAM', 'TAM_MID', 'Tamarin', ''), ('TAP', 'TAP_MID', 'Tapir', ''), ('MAR', 'MAR_MID', 'Marmot', '')]),
]
SOUNDS = [
    ('Levels', [('SAVA_SFX', 'Savannah Snarl'), ('BAM_SFX', 'Bamboo Baffle'), ('STA_SFX', 'In a Stalactite Spot'), ('COV_SFX', 'Cover Your Tracks'),
                ('GUL_SFX', "Don't Be Gull-able"), ('GEY_SFX', 'Geyser Golf'), ('NIL_SFX', 'After the Nile Crocodile'), ('JINA', 'Sphinx Jinx'),
                ('VIN_SFX', 'Another Vine Mess'), ('GRI_SFX', 'Grin and Capybara It'), ('WAL_SFX', 'The Nightwalkers'), ('MON_S', 'Monkey Tales'),
                ('WT_S', 'Wild Things'), ('RAVSFX', 'Raven Lunatics')]),
    ('Country maps', [('KEN_SFX', 'Kenya'), ('TAS_SFX', 'Tasmania'), ('ICE_SFX', 'Iceland'), ('EGY_SFX', 'Egypt'), ('COL_SFX', 'Colombia'),
                      ('BEL_SFX', 'Belize'), ('CAN_SFX', 'Vancouver Island')]),
    ('Menus', [('COM_SFX', 'The Comvee'), ('TITL_SFX', 'Title Screen')]),
    ('Filed under the animals', [('BONGO_S', 'Bongo'), ('TIG_SFX', 'Tasmanian Tiger'), ('FOX_SFX', 'Arctic Fox'), ('LIO_SFX', 'Lion'),
                                 ('TAM_SFX', 'Tamarin'), ('TAP_SFX', 'Tapir'), ('MAR_SFX', 'Marmot')]),
]

# All 128 voice clips: file, channel, the words. Written down by software first
# and then set right where they made no sense; a (?) marks the ones still in doubt.
VOICES = [
    ('Eliza on the savannah', 'XA1', {
        0: "Don't let them get any closer!", 1: 'I wish I had bamboo to hide in.', 2: "Those are wild dogs. I hear they're kind of dangerous.",
        3: 'Go as fast as you can, Kitala!', 4: "I'll never let you put my friend in a cage!", 5: "It looks like I'll blend in around here.",
        6: 'Hey, this is cool!', 7: "You can't see me, you can't see me.", 8: "Oh no! There's the main poacher!", 9: "There's Kip, he's mean!",
        10: "Oh no, there's Kip's henchman, Biederman!", 11: "There's Biederman! I better stay away from him.",
        12: "I'm going to have to pick up all this charcoal or we'll be stuck here.", 13: 'Do I have to pick up every piece?',
        14: "I hope those poachers aren't nearby.", 15: 'Come on, Kitala! The charcoal is gone!', 16: 'Better charcoal up here, Kitala!'}),
    ('Eliza on the savannah', 'XA2', {8: "Don't look back, Kitala!", 9: 'Oh no, now I have to start over!'}),
    ('Poachers', 'XA1', {
        17: "You can't outrun me for long, kiddie! (?)", 18: "That kid has most of the charcoal. I'd better move on.", 19: 'Tell me where that bongo is!',
        20: 'Hey, little girl! Come back here!', 21: "You're fast for a kid!", 22: 'She can carry a lot. I should move on, I guess. (?)',
        23: 'Kip would want me to bait another trail now!'}),
    ('Poachers', 'XA3', {
        22: "You're that little Thornberry! Stop!", 23: 'Come back, I only want to talk.', 24: "Curse that girl! I'd better go bait another trail! (?)",
        29: "Hey! I've got some bongo chow for ya! Yum yum!", 31: "Hey, where'd she go?"}),
    ('Wild dogs', 'XA1', {
        24: '(Growling)', 25: "We know a trick. Come here, we'll show it to you.", 26: 'Where are you? Come back and take us for a walk!',
        27: 'She disappeared like she was a zebra or something.', 28: "Is somebody's stomach growling? Nah, that's me.", 29: "Let's play fetch!",
        30: 'You look hungry. Care for a bite?', 31: 'Better slow down, you might trip.'}),
    ('Near water', 'XA2', {
        0: 'Wait for me!', 1: 'Here I come!', 3: 'Up we go!', 5: 'Phew! Made it!', 6: 'That was close.', 7: "I'd better be careful. I don't want to fall in.",
        10: 'Oh no! I fell in!', 11: "Oops, I'm in the Nile for a while!", 12: 'This is no time for a dip!', 13: 'Oh no! A croc got us!',
        14: 'Oh, he put the bite on us that time!', 15: 'That was close. (Another take)', 16: "I don't want them to get too close.",
        17: 'Those crocodiles could be trouble!', 18: 'I have to get to the sandbar!', 19: "Where's a turtle when you need one?", 20: 'Hey, stop it!'}),
    ('Playing golf', 'XA2', {
        21: 'I hope I can do that every time!', 22: 'Not many left!', 23: 'I almost have them all.', 24: 'Hey, the ice is rumbling!',
        25: 'I feel a geyser coming.', 26: 'I can feel a geyser coming beneath my feet!'}),
    ('Playing golf', 'XA3', {15: 'No ifs, ands or putts about that hole!', 16: "I think there's a really big mole under the ice, or the geyser is about to erupt!"}),
    ('Teasing at the river', 'XA2', {
        27: "How's the water?", 28: "Sure you're going the right way?", 29: 'Enjoy jumping puddles?', 30: "You're gonna make a big splash around here.",
        31: 'Bombs away!'}),
    ('Whistles and vines', 'XA2', {4: "Your whistle sounds like it's wearing out."}),
    ('Whistles and vines', 'XA3', {
        1: "Where did you learn to whistle like that? It's fascinating!", 2: "Let's go up here, where I can hear your whistle better.",
        3: 'Oh no, I slipped!', 4: "Yikes, I'm going to fall!"}),
    ('Eliza in the dark', 'XA3', {
        5: "It's so dark in here.", 6: 'This is like being in a cave!', 7: "I hope I don't trip over anything!",
        8: "I can barely see my hand in front of my face! At least I hope that's my hand.", 9: 'Hello? My name is Eliza. Who are you?',
        10: 'Who are you? Where are you?', 11: "Just a few more and I'll be through.", 12: "I'm down to just a few more of these practical jokers.",
        13: "One more, and I'm done.", 14: "Phew, I'm down to the last one."}),
    ('Voices in the dark', 'XA3', {
        17: '(A scream)', 18: '(Laughing)', 19: "You might as well give up. You'll never find the gemstones.",
        20: "You'll learn to like the darkness in a couple of months or so.", 21: "Careful you don't stub your toe in the dark.",
        25: "You might as well give up. You'll never find the gemstones. (Another voice)",
        26: "If you had one of the gems you could see in here. But you don't!",
        27: "You'll learn to like the darkness in a couple of months or so. (Another voice)",
        28: "Careful you don't stub your toe in the dark. (Another voice)"}),
    ('Voices in the dark', 'LONGXA', {6: 'We were just kidding!', 7: "Can't you take a joke?", 8: "Can't you take a joke? (Another voice)"}),
    ('Darwin', 'XA2', {2: "Goodness! They don't look very clean, do they?"}),
    ('Darwin', 'XA3', {0: "I just know I'll be a mess before this is over!"}),
    ('Darwin', 'LONGXA', {
        5: "How will I ever get across now? There are more swamp hogs all the time! They do seem to be following a pattern, though. If I learn it and watch my timing, perhaps I can get past them.",
        14: 'Meet you on the other side, Eliza!',
        30: "Well, we monkeys don't usually let this get around, but you could put tree sap on your hands. Then you'd have a better grip when you swing through branches. We call it... monkey gloves."}),
    ('Looking for tracks', 'LONGXA', {
        1: "There's still some tracks left!", 2: "As soon as I get these last tracks, it'll be a clean sweep!",
        3: "I hope the devils don't find the tiger before I do!", 4: 'If the devils get to the tiger first, he may really become extinct.'}),
    ('The devils, backward', 'LONGXA', {
        19: 'Bye! (?)', 20: '(A yell)', 21: 'Here now, come back you!', 22: 'Run you can, but hide you cannot!',
        23: 'Cover you forever we knew the eagle could not. (?)', 24: 'Up what goes, down must come.', 25: "Forever up there you can't stay!",
        26: 'Fly if you were meant to, wings you would have had. (?)', 27: 'In range, back you are now.', 28: 'Back down to Earth, what brought you? (?)',
        29: 'To our level, back down you are.'}),
    ('The Nile lion', 'LONGXA', {
        9: "We can't swim across here, we have to jump across on the logs and turtles. Don't worry, the logs won't mind.",
        10: "Those vultures are sneaky, they'll try to knock us into the water where the crocs are!",
        11: 'Those crocs are the most dangerous things around here! At least since I retired.',
        12: "We have to stay away from those crocs! They look slow on land but they're speedy in the water.",
        13: "Those softshell turtles are tougher than they look. Their shells are thick and leathery and give 'em a lot of protection, most anything will bounce off them."}),
    ('Conversations', 'LONGXA', {
        17: "Excuse me, but aren't you a bongo? Yes, I am. But who are you? My name's Eliza. My name's Kitala. And I'm lost. (And on from there.)",
        15: "Charcoal, my favorite! No, Kitala! We can't stay here, the poachers will find us!",
        16: "Time to set out the charcoal in a line down the trail. Why are we doing this? It's because the bongos like to eat charcoal.",
        18: "Hi, my name's Eliza. Hello. You're very well spoken for someone without stripes. (Eliza meets the zebra.)",
        0: "Excuse me! Hello? What's this? A chimp in the bamboo forest? (Darwin finds Kitala's herd.)",
        31: "Had you fooled! You should've seen yourself. That wasn't funny, you were scaring me."}),
    ('Conversations', 'XA3', {30: 'Welcome to the grasslands. Not much chance for camouflage out here.'}),
]

SPRITES = {
    'ACADIAICON': ('Acacia Branch', 'What Eliza hides behind on the savannah.'), 'BAN_ICON': ('Banana', ''), 'FISHICON': ('Fish', ''),
    'FRUITICON': ('Fruit', ''), 'GEMICON': ('Gem', ''), 'WHISTLEICON': ('Whistle', ''),
    'PARICON': ('Golf Score', 'The numbers and the word for your golf score.'), 'GEYSER': ('Geyser', 'Six frames of water.'), 'STEAM': ('Steam', 'Six frames of steam.'),
}
MENU_PIECES = ['Green Panel'] + [f'Gold Frame {i}' for i in range(1, 9)] + ['Gold Line'] + [f'Thin Frame {i}' for i in range(1, 9)] + [
    'Left Arrow', 'Right Arrow', 'Down Arrow', 'Up Arrow', 'Square', 'Circle', 'Cross', 'Triangle', 'Grey Block', 'Pointer', 'Letters']

ABOUT = {
    'Movies': 'All 27 of them, played from your disc. Press on the picture to pause.',
    'Models': 'Everyone and everything in 3D, with every move in their files. A gold dot marks a Hidden Find.',
    'Places': 'Every painted backdrop, from every camera. The numbers pick out the pieces that stand in front.',
    'Music': 'Played here from the notes and instruments on your disc. The game adds an echo to some of it.',
    'Sounds': 'Every sound effect on the disc, a pad each.',
    'Voices': 'All 128 voice lines. A (?) means we are not sure of the words.',
    'Pictures': 'The small ones: icons, puffs of steam, and the pieces of the menus.',
    'Files': 'What the disc is made of, and what this page has no way to show.',
}


def tim_size(b, at):
    """How long the TIM at `at` is."""
    _, flags = struct.unpack_from('<2I', b, at)
    size = 8
    for _ in range(2 if flags & 8 else 1):
        size += struct.unpack_from('<I', b, at + size)[0]
    return size


def layer_tiles(b, level, at):
    """Where the packed tiles of the layer at `at` are, and how long they are.
    They follow one another in the level's file (psx_tim.c unpacks them)."""
    count = struct.unpack_from('<H', b, at + 48)[0]
    first, *_, last = struct.unpack_from(f'<{count}I', b, at + 52) * 2
    end, pixels = level + last, 0
    while b[end]:
        c = b[end]
        pixels += b[end + 1] & 31 if c & 128 else c & 63
        end += 2 if c & 192 else 1 + c
    assert pixels == 1024, at
    return level + first, end + 1 - level - first


def quoted(words):
    """A voice line as a list has room for it: its first few words."""
    short = words
    if len(short) > 40:
        short = short[:38].rsplit(' ', 1)[0].rstrip(',.!?:') + '...'
    return short


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    folder = Path(sys.argv[1])
    exe = (folder / 'SLUS_011.28').read_bytes()
    baf = (folder / 'GAME.BAF').read_bytes()
    word = lambda at: struct.unpack_from('<I', exe, at - EXE_BASE + EXE_HEADER)[0]
    text = lambda at: exe[at - EXE_BASE + EXE_HEADER:].split(b'\0', 1)[0].decode('latin1')

    # A file's sector and size sit with the name before it.
    files, numbers, at = {}, [], FILE_TABLE
    while EXE_BASE <= word(at) < EXE_BASE + len(exe):
        numbers.append((text(word(at)), word(at + 4), word(at + 8)))
        at += 12
    names = {}
    for i, (name, _, _) in enumerate(numbers):
        sector, size = numbers[i - 1][1:] if i else (0, 0x400)
        files[name] = (sector * 2048, size)
        names[i + 1] = name
    left = set(files)

    def place(name):
        left.discard(name)
        return files[name]

    out = ["; What is where on the disc, for the launcher's Field Guide. Written by", '; tools/disc_index.py: change the names there, not here. Names and places only.']
    line = lambda *fields: out.append(' | '.join(str(f) for f in fields if f != ''))

    def tab(name):
        out.append('')
        out.append(f'@ {name} | {ABOUT[name]}')

    tab('Movies')
    for group, movies in MOVIES:
        out.append(f'# {group}')
        for file, second, name, about in movies:
            line('movie', name, f'FMV/{file}.STR', second, about)

    tab('Models')
    for group, models in MODELS:
        out.append(f'# {group}')
        for file, words in models.items():
            name, about = words if isinstance(words, tuple) else (words, '')
            where, size = place(f'{file}.WDL')
            line('model', name, 'GAME.BAF', where, size, about)

    # Every view and every layer of every level.
    views = {}
    for i in range(LEVELS):
        name = names[word(LEVEL_TABLE + 20 * i + 4)]
        where, size = place(name)
        level, at, palettes = name[:-4], where, {}
        records = []
        while at + 8 <= where + size and baf[at]:
            length, kind = struct.unpack_from('<IH', baf, at)
            if length < 8:
                break
            records.append((kind, at, length))
            at += length
        for kind, at, length in records:
            if kind == VIEW:
                view, offset, bytes_ = struct.unpack_from('<3I', baf, at + 8)
                views[level, view] = [where + offset, bytes_, []]
                assert baf[where + offset + 2:where + offset + 4] == b'\x00\x38', (level, view)   # an MDEC picture's mark
                palettes[view] = at + PALETTE
        for kind, at, length in records:
            if kind == LAYER:
                view, order = struct.unpack_from('<2I', baf, at + 20)
                views[level, view][2].append((order, at, *layer_tiles(baf, where, at), palettes[view]))

    tab('Places')
    for group, levels in PLACES:
        out.append(f'# {group}')
        chosen = [(key, VIEWS[key][1]) for key in VIEWS if VIEWS[key][0] == group]
        for level, name in levels:
            own = sorted(v for l, v in views if l == level and (l, v) not in VIEWS)
            for n, v in enumerate(own, 1):
                shown = name if len(own) == 1 and name != 'View' else f'{name} {n}' if name == 'View' else f'{name}, view {n}'
                chosen.append(((level, v), shown))
        for key, name in chosen:
            where, size, layers = views.pop(key)
            line('view', name, 'GAME.BAF', where, size, '512x240')
            for _, at, tiles, length, palette in sorted(layers):
                line('layer', at, LAYER_HEAD, tiles, length, palette)
    assert not views, views

    tab('Music')
    for group, tunes in TUNES:
        out.append(f'# {group}')
        for file, bank, name, about in tunes:
            line('tune', name, 'GAME.BAF', place(f'{file}.SEQ')[0], place(f'{bank}.VH')[0], place(f'{bank}.VB')[0], about)

    tab('Sounds')
    for group, banks in SOUNDS:
        out.append(f'# {group}')
        for bank, name in banks:
            line('kit', name, 'GAME.BAF', place(f'{bank}.VH')[0], place(f'{bank}.VB')[0])

    tab('Voices')
    spoken, group_now = set(), None
    for group, file, lines in VOICES:
        if group != group_now:
            out.append(f'# {group}')
            group_now = group
        for channel, words in lines.items():
            assert '|' not in words and (file, channel) not in spoken, (file, channel)
            spoken.add((file, channel))
            line('voice', quoted(words), f'XA/{file}.XA', channel, words if quoted(words) != words else '')
    assert len(spoken) == 128, len(spoken)

    tab('Pictures')
    out.append('# Icons and effects')
    for file, (name, about) in SPRITES.items():
        where, _ = place(f'{file}.WDL')
        chunks = 0
        while baf[where + 16 * (chunks + 1):][:10] != b'TERMINATOR':
            chunks += 1
        first = where + 16 * (chunks + 2)
        size = sum(struct.unpack_from('<I', baf, where + 16 * (k + 1) + 12)[0] for k in range(chunks))
        line('tim', name, 'GAME.BAF', f'{first} x{chunks}' if chunks > 1 else first, size, about)
    out.append('# The loading screen')
    main_at, _ = place('MAIN.WDL')
    chunks, at = {}, main_at + 16
    begin = main_at + 16
    while baf[begin:begin + 10] != b'TERMINATOR':
        begin += 16
    begin += 16
    while baf[at:at + 10] != b'TERMINATOR':
        length = struct.unpack_from('<I', baf, at + 12)[0]
        chunks[baf[at:at + 12].split(b'\0')[0].decode()] = (begin, length)
        begin += length
        at += 16
    where, size = chunks['LOADING']
    line('view', 'Loading', 'GAME.BAF', where, size, '512x240')
    where, size = chunks['LOADSPRITE']
    line('tim', 'Continue', 'GAME.BAF', where, tim_size(baf, where))
    out.append('# A menu that is never drawn')
    sheet = chunks['MENU_GTIM'][0]
    sheet_size = tim_size(baf, sheet)
    left_x, top_y = struct.unpack_from('<2H', baf, sheet + 12)
    for i, name in enumerate(MENU_PIECES):
        r = struct.unpack_from('<9H', baf, chunks['MENU_GDAT'][0] + 4 + 36 * i)
        bits = {16: 4, 256: 8}[r[8]]
        line('tim', name, 'GAME.BAF', f'{sheet} {bits}bit {r[0] - left_x} {r[1] - top_y} {r[2]} {r[3]} {r[6] - left_x} {r[7] - top_y}', sheet_size,
             'The game gets 28 of these pieces ready, but we found nothing that draws them.' if i == 0 else '')

    # What is left of GAME.BAF: code, and the list of names.
    code = sorted(n for n in left if n.endswith('.BIN'))
    left -= set(code)
    assert left == {'SLUS_01128.XMAP'}, left
    kinds = lambda end: sum(n.endswith(end) for n in files)
    tab('Files')
    out.append('# On the disc')
    line('file', 'SYSTEM.CNF', '70 bytes', 'Tells the PlayStation which file is the game.')
    line('file', 'SLUS_011.28', f'{len(exe) // 1024} KB', 'The game itself: the code every level shares. The letters it writes with are drawn from MAIN.WDL, in GAME.BAF.')
    line('file', 'GAME.BAF', f'{len(baf) / 1048576:.1f} MB', f'{len(files)} files in one. {kinds(".WDL")} with models and small pictures, {kinds(".ROM")} levels, {kinds(".SEQ")} tunes, {kinds(".VH")} banks of sounds, {len(code)} pieces of code and one list of names.')
    line('file', 'BIN', '14 files', 'The code of each level, a second time. GAME.BAF has it too.')
    line('file', 'FMV', '27 files', 'The movies. They are most of the disc.')
    line('file', 'XA', '4 files', 'The voice lines, 32 at once in each file, a slice of each in turn.')
    line('file', 'ZZZ.ZZZ', '25 MB', 'A second copy of the first Kenya movie. It seems to be there only to take up room at the end of the disc.')
    out.append('# Inside GAME.BAF')
    line('file', 'Level layouts', f'{LEVELS} levels', 'Where everything stands, where you can walk, where the cameras are and what sets things off. The Places come out of these files, but the rest is numbers.')
    line('file', 'Level code', f'{len(code)} files', 'What makes each level do what it does.')
    line('file', 'The letters', 'in MAIN.WDL', "The font the game writes with, packed in a way of its own. It isn't shown here yet.")
    line('file', 'SLUS_01128.XMAP', f'{files["SLUS_01128.XMAP"][1] // 1024} KB', "The developers' own list of names for the game's code, from an older build. They probably never meant to leave it on the disc.")

    OUT.write_text('\n'.join(out) + '\n', encoding='utf-8')
    items = sum(l.split(' ')[0] in ('movie', 'model', 'view', 'tune', 'kit', 'voice', 'tim', 'file') for l in out)
    print(f'{OUT.relative_to(ROOT)}: {items} things, {OUT.stat().st_size // 1024} KB')


if __name__ == '__main__':
    main()
