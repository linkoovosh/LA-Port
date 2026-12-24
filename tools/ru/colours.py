# LinkoArts (fork): the colour and pattern names of the pieces in Russian. GPL-3.0-or-later.
import re

BASE = {  # a colour, as it stands alone; the second form goes after a "light-" / "dark-" prefix when it differs
 'Black':'чёрный','White':'белый','Blue':'синий','Gray':'серый','Red':'красный','Green':'зелёный','Brown':'коричневый',
 'Gold':'золотой','Golden':'золотистый','Pink':'розовый','Orange':'оранжевый','Navy':'тёмно-синий','Yellow':'жёлтый','Olive':'оливковый',
 'Cream':'кремовый','Silver':'серебристый','Teal':'сине-зелёный','Beige':'бежевый','Indigo':'индиго','Ivory':'слоновая кость',
 'Purple':'фиолетовый','Taupe':'серо-коричневый','Off-White':'молочно-белый','Burgundy':'бордовый','Sandstone':'песочный',
 'Lime':'лаймовый','Fuchsia':'фуксия','Cyan':'голубой','Platinum':'платиновый','Almond':'миндальный','Tan':'светло-коричневый',
 'Walnut':'ореховый','Sand':'песочный','Aqua':'цвет морской волны','Aquamarine':'аквамарин','Coral':'коралловый','Slate':'графитовый',
 'Charcoal':'угольный','Chartreuse':'жёлто-зелёный','Magenta':'пурпурный','Rose':'розовый','Lilac':'сиреневый','Cinnamon':'коричный',
 'Ocher':'охра','Sage':'шалфейный','Mint':'мятный','Russet':'красно-коричневый','Chestnut':'каштановый','Chocolate':'шоколадный',
 'Ecru':'небелёный','Pewter':'оловянный','Scarlet':'алый','Amber':'янтарный','Anthracite':'антрацитовый','Seafoam':'морская пена',
 'Peach':'персиковый','Bronze':'бронзовый','Cherry':'вишнёвый','Rainbow':'радужный','Khaki':'хаки','Multicolor':'разноцветный',
 'Stone':'каменный серый','Maroon':'тёмно-бордовый','Cedar':'кедровый','Raspberry':'малиновый','Violet':'фиолетовый','Plum':'сливовый',
 'Turquoise':'бирюзовый','Ash':'пепельный','Champagne':'шампань','Cocoa':'какао','Lettuce':'салатовый','Strawberry':'клубничный',
 'Tangerine':'мандариновый','Ginger':'рыжий','Sapphire':'сапфировый','Oyster':'жемчужно-серый','Terracotta':'терракотовый',
 'Titanium':'титановый','Apricot':'абрикосовый','Cornflower':'васильковый','Cranberry':'клюквенный','Eggplant':'баклажановый',
 'Emerald':'изумрудный','Fern':'папоротниковый','Gunmetal':'воронёная сталь','Oxblood':'бычья кровь','Rust':'ржавый','Salmon':'лососёвый',
 'Camel':'верблюжий','Brandy':'коньячный','Drab':'серо-зелёный','Honey':'медовый','Lavender':'лавандовый','Marsala':'марсала',
 'Mauve':'лиловый','Mustard':'горчичный','Nude':'телесный','Onyx':'оникс','Obsidian':'обсидиановый','Putty':'серо-бежевый',
 'Ruby':'рубиновый','Toffee':'ирисовый','Topaz':'топазовый','Grape':'виноградный','Mink':'норковый','Steel':'стальной',
 'Turquoise':'бирюзовый','Clear':'прозрачный','Neutral':'нейтральный','Port':'винный','Copper':'медный','Opaline':'опаловый',
 'Pearl':'жемчужный','Pearlescent':'перламутровый','Iridescent':'переливчатый','Natural':'натуральный','Tricolor':'трёхцветный',
 'Diamond':'с бриллиантами','Monochrome':'чёрно-белый','Grayscale':'в серых тонах','Two-Tone':'двухцветный','Multi':'разноцветный',
 'Tortoiseshell':'черепаховый','Straw':'соломенный','Moss':'мшистый',
 'Blue-Green':'сине-зелёный','Pink-Orange':'розово-оранжевый','Aquamarine-Orange':'аквамарин с оранжевым','Black-Blue':'чёрно-синий',
 'Black-Gray':'чёрно-серый','Black-White':'чёрно-белый','Coral-Light':'кораллово-светлый','Cyan-Light':'голубой, светлый',
 'Blue-Purple':'сине-фиолетовый','Pink-Coral':'розово-коралловый','Pink-Sky':'розово-небесный','Indigo-White':'индиго с белым',
 'Blue-Hot':'сине-яркий','Magenta-Teal':'пурпурно-бирюзовый','Navy-Cyan':'сине-голубой','Gray-Blue':'серо-синий','Orange-Brown':'оранжево-коричневый',
 'Orange-Teal':'оранжево-бирюзовый','Pink-Black':'розово-чёрный','Red-Green':'красно-зелёный','Teal-Yellow':'бирюзово-жёлтый',
 'Pink-Blue':'розово-синий','Yellow-Blue':'жёлто-синий','Yellow-Orange':'жёлто-оранжевый',
}
PAIR = {  # two words that are one colour or one pattern
 'Light Blue':'голубой','Baby Blue':'нежно-голубой','Sky Blue':'небесно-голубой','Icy Blue':'ледяной голубой','Midnight Blue':'полуночно-синий',
 'Powder Blue':'бледно-голубой','Ocean Blue':'океанский синий','Royal Blue':'королевский синий','Navy Blue':'тёмно-синий','Electric Blue':'ярко-синий',
 'Forest Green':'лесной зелёный','Emerald Green':'изумрудный','Lime Green':'лаймовый','Olive Green':'оливковый','Fern Green':'папоротниковый',
 'Moss Green':'мшисто-зелёный','Mint Green':'мятный','Sage Green':'шалфейный','Hot Pink':'ярко-розовый','Rose Gold':'розовое золото',
 'White Gold':'белое золото','Pale Gold':'бледно-золотой','Blood Red':'кроваво-красный','Ruby Red':'рубиновый','Cherry Red':'вишнёвый',
 'Port Red':'винно-красный','Golden Yellow':'золотисто-жёлтый','Dirty White':'грязно-белый','Burnt Orange':'жжёный оранжевый','Dark Sand':'тёмно-песочный',
 'Ash Gray':'пепельно-серый','Slate Gray':'графитово-серый','Steel Gray':'стальной серый','Storm Gray':'грозовой серый','Sage Gray':'серо-шалфейный',
 'Cool Gray':'холодный серый','Warm Gray':'тёплый серый','Cornflower Blue':'васильковый','Gun Metal':'воронёная сталь','Moss Gray':'мшисто-серый',
 'Leopard Print':'~леопардовый принт','Tiger Print':'~тигровый принт','Zebra Print':'~принт «зебра»','Cow Print':'~коровий принт','Dog Print':'~принт с собаками',
 'Cheetah Print':'~принт «гепард»','Snake Print':'~змеиный принт','Skull Print':'~с черепами','US Flag':'~с флагом США','Barbed Wire':'~колючая проволока',
 'Skull & Crossbones':'~череп и кости','Eastern Dragon':'~восточный дракон','Heather Melange':'~меланж','Space Dye Melange':'~меланж','Space Dye':'~переходы цвета',
 'Acid Wash':'~кислотная варка','Sand Wash':'~варёный','Bleach Wash':'~выбеленный','Gray Wash':'серый, варёный','Tie Dye':'~тай-дай','Digital Camo':'~цифровой камуфляж',
 'Tiger Camo':'~тигровый камуфляж','Duck Camo':'~охотничий камуфляж','Leafy Camo':'~камуфляж с листвой','Forest Camo':'~лесной камуфляж','Desert Camo':'~пустынный камуфляж',
 'Hunting Camo':'~охотничий камуфляж','Woodland Camo':'~лесной камуфляж','Color Block':'~цветные блоки','Hula Girl':'~с гавайской танцовщицей','Tropical Palms':'~с пальмами',
 'Tropical Leaf':'~с тропическими листьями','Tropical Leaves':'~с тропическими листьями','Palm Leaves':'~с пальмовыми листьями','Palm Tree':'~с пальмой','Gothic Script':'~готические буквы','Oil Slick':'~бензиновый отлив',
 'Buffalo Plaid':'~крупная клетка','Buffalo Check':'~крупная клетка','Polka Dot':'~в горошек','Criss-Cross':'~крест-накрест','Lightning Strike':'~с молнией',
 'Heel Tab':'~цветной задник','Patent Leather':'~лакированная кожа','Distressed Leather':'~потёртая кожа','Lacquered Leather':'~лакированная кожа','Embossed Leather':'~тиснёная кожа',
 'Gum Sole':'~каучуковая подошва','Raw Indigo':'~сырой деним, индиго','Vice City':'~Vice City','Gold Chain':'~с золотой цепью','Chain Print':'~с цепями','Beach Huts':'~с пляжными домиками',
 'Nautical Star':'~морская звезда','Spider Web':'~паутина','Dollar Bills':'~с долларами','Dollar Sign':'~со знаком доллара','Contrast Stitching':'~контрастная строчка','Sun Bleached':'~выгоревший','Sun Faded':'~выгоревший','Desert Island':'~с необитаемым островом','Chocolate Brown':'шоколадный','Contrast Stitch':'~контрастная строчка',
}
PREFIX = {'Light':'светло-','Dark':'тёмно-','Pale':'бледно-','Bright':'ярко-','Deep':'тёмно-','Neon':'неоново-','Fluoro':'неоново-','Pastel':'пастельно-','Cool':'холодный ','Warm':'тёплый ',
 'Muted':'приглушённый ','Dusty':'пыльный ','Soft':'мягкий ','Rich':'насыщенный ','Vibrant':'яркий ','Vivid':'яркий ','Medium':'средний ','Hot':'ярко-','Icy':'ледяной ','Earthy':'землистый ',
 'Smoky':'дымчатый ','Burnt':'жжёный ','Misty':'туманный ','Electric':'ярко-','Faint':'бледно-','Dull':'тусклый ','Metallic':'металлик, ','Matte':'матовый ','Royal':'королевский ','Midnight':'полуночный ',
 'Dirty':'грязно-','Extra':'','Classic':'классический ','Baby':'нежно-','Storm':'грозовой ','Powder':'бледно-','Forest':'лесной ','Blood':'кроваво-','Sky':'небесно-','Ocean':'морской ','Raw':'сырой ','Polished':'полированный ','Celestial':'небесный ','Fluro':'неоново-','Snow':'снежно-','Gloss':'глянцевый ','Peacock':'павлиний ','Autumn':'осенний ','Desert':'пустынный ','Iron':'железный ','Sun-Bleached':'выгоревший ','Mousy':'мышиный ','Honey':'медово-'}
STATE = {'Faded':'выцветший','Pre-Faded':'выцветший','Stained':'в пятнах','Worn':'поношенный','Bleached':'выбеленный','Weathered':'потёртый','Distressed':'потёртый','Disheveled':'потрёпанный','Shabby':'потрёпанный','Creased':'мятый','Cracked':'потрескавшийся','Ripped':'рваный','Vintage':'винтажный','Retro':'в ретро-стиле','Overdye':'перекрашенный','Clean':'чистый'}
TAIL = {'Camo':'камуфляж','Print':'с рисунком','Leather':'кожа','Plaid':'в клетку','Tartan':'в клетку','Melange':'меланж','Heather':'меланж','Striped':'в полоску','Stripe':'в полоску','Stripes':'в полоску','Pinstripe':'в тонкую полоску','Paisley':'пейсли','Suede':'замша',
 'Snakeskin':'под змею','Snake':'со змеёй','Ombre':'омбре','Gradient':'переход цвета','Fade':'переход цвета','Logo':'с логотипом','Floral':'в цветах','Flower':'с цветами','Flowers':'с цветами','Wash':'варёный','Stonewash':'варёный','Satin':'атлас','Lace':'кружево','Tiger':'тигровый узор','Leopard':'леопардовый узор','Zebra':'узор «зебра»','Cheetah':'узор «гепард»',
 'Glitter':'с блёстками','Sparkles':'с блёстками','Mesh':'сетка','Heel':'цветной задник','Tab':'','Linen':'лён','Dye':'окрашенный','Rhinestone':'со стразами','Diamante':'со стразами','Canvas':'холст','Digital':'цифровой узор','Tropical':'тропики','Gum':'каучуковая подошва','Sole':'цветная подошва','Skull':'с черепом','Skulls':'с черепами','Denim':'деним','Sun':'с солнцем','Checkered':'в шашечку','Checked':'в клетку',
 'Gator':'под крокодила','Alligator':'под крокодила','Crocodile':'под крокодила','Sequin':'с пайетками','Abstract':'абстракция','Fish':'с рыбами','Lens':'линзы','Velvet':'бархат','Crochet':'вязаный','Viscose':'вискоза','Tie':'тай-дай','Bleach':'выбеленный','Botanical':'с растениями','Stitching':'со строчкой','Stitch':'со строчкой','Geometric':'геометрия','Geo':'геометрия','Patent':'лакированный','Space':'переходы цвета',
 'Weave':'плетёный','Woven':'плетёный','Block':'цветные блоки','Blocks':'цветные блоки','Colorblock':'цветные блоки','Leafy':'с листвой','Leaf':'с листьями','Leaves':'с листьями','Pattern':'с узором','Patterned':'с узором','Speckled':'в крапинку','Flecked':'в крапинку','Duck':'охотничий','Text':'с надписью','Script':'с надписью','Studded':'с заклёпками','Edge':'с кантом','Trim':'с кантом','Stars':'со звёздами','Star':'со звездой','Starry':'со звёздами',
 'Band':'с полосой','Bands':'с полосами','Line':'с линией','Gun':'с пистолетом','Nautical':'морской мотив','Palm':'с пальмой','Palms':'с пальмами','Acrylic':'акрил','Collar':'цветной воротник','Flaming':'с пламенем','Flame':'с пламенем','Flames':'с пламенем','Fire':'с пламенем','Reflective':'светоотражающий','Mirrored':'зеркальный','Ornate':'с орнаментом','Ornamental':'с орнаментом','Roses':'с розами','Embroidered':'с вышивкой','Embellished':'с украшением','Raffia':'рафия','Zipped':'на молнии',
 'Girl':'с девушкой','Dagger':'с кинжалом','Graphic':'с рисунком','Design':'с рисунком','Large':'крупный рисунок','Small':'мелкий рисунок','Jacquard':'жаккард','Marbled':'под мрамор','Marble':'под мрамор','Acid':'кислотная варка','Contrast':'контрастный','Mono':'однотонный','Glass':'стекло','Scales':'чешуя','Scale':'чешуя','Graffiti':'граффити','Butterfly':'с бабочкой','Cat':'с кошкой','Crepe':'креп','Hearts':'с сердцами','Heart':'с сердцем',
 'Gothic':'готический','Effect':'','Chainlink':'с цепями','Chain':'с цепью','Grass':'с травой','Broderie':'вышивка ришелье','Lacquered':'лакированный','Seersucker':'жатая ткань','Anchor':'с якорем','Wings':'с крыльями','Winged':'с крыльями','Foil':'фольга','Sleeves':'цветные рукава','Spikes':'с шипами','Wires':'с проводами','Nylon':'нейлон','Polyester':'полиэстер','Ripstop':'рипстоп','Silk':'шёлк','Grid':'в сетку','Americana':'американский мотив','Dotty':'в горошек','Dotted':'в горошек','Dot':'в горошек',
 'Resin':'смола','Windowpane':'в крупную клетку','Gingham':'в мелкую клетку','Ditsy':'в мелкий цветочек','Coastal':'морской мотив','Cow':'коровий узор','Marquee':'с вывеской','Eagle':'с орлом','Bejeweled':'с камнями','Panels':'со вставками','Hunting':'охотничий','Knife':'с ножом','Brushstroke':'мазки кисти','Swirl':'с завитками','Ship':'с кораблём','Lion':'со львом','Embossed':'с тиснением','Detail':'с отделкой','Reaper':'со Смертью','Buffalo':'в крупную клетку','Spider':'с пауком','Tribal':'племенной узор','Pave':'россыпь камней',
 'Tiles':'мозаика','Tile':'мозаика','Tiled':'мозаика','Angels':'с ангелами','Angel':'с ангелом','Splotches':'в кляксах','Bib':'с нагрудником','Diagonal':'диагональ','Slanted':'диагональ','Horizontal':'поперёк','Sketch':'набросок','Sunburst':'с лучами','Tag':'с тегом','Ceramic':'керамика','Cotton':'хлопок','Fiberglass':'стекловолокно','Monogrammed':'с монограммой','Twill':'саржа','Neoprene':'неопрен','Paint':'в краске','Painted':'расписной','Rib':'в рубчик','Knit':'трикотаж','Stag':'с оленем','Sunset':'с закатом','Textured':'фактурный','Blossom':'с цветением','Blossoms':'с цветением',
 'Alien':'с пришельцем','Animal':'звериный узор','Beach':'пляжный мотив','Jellyfish':'с медузами','Landscape':'пейзаж','Samurai':'с самураем','Koi':'с карпами','Sealife':'морские обитатели','Bow':'с бантом','Boxer':'с боксёром','Bullets':'с пулями','Bulldog':'с бульдогом','Eyeball':'с глазом','Eyes':'с глазами','Cherries':'с вишнями','Clouds':'с облаками','Cloudy':'с облаками','Cherub':'с херувимом','Chrysanthemum':'с хризантемами','Cobra':'с коброй','Cork':'пробка','Crane':'с журавлём','Bunny':'с кроликом','Padded':'стёганый','Tiki':'тики','Dog':'с собакой','Dolphin':'с дельфином','Fan':'с веером','Dragonfly':'со стрекозой',
 'Dragon':'с драконом','Masks':'с масками','Mask':'с маской','Drama':'театральный','Eclectic':'пёстрый','Modern':'современный','Feather':'с перьями','Flail':'с кистенём','Dice':'с костями','Torch':'с факелом','Skin':'под кожу','Bolts':'с болтами','Polarized':'поляризованный','Gorilla':'с гориллой','Fleece':'флис','Shark':'с акулой','Sharks':'с акулами','Hammerhead':'с рыбой-молотом','Hannya':'с маской Хання','Hickory':'в полоску','Irezumi':'в стиле ирэдзуми','Waves':'с волнами','Jazzy':'пёстрый','Lips':'с губами','Lotus':'с лотосом','Martini':'с мартини','Refractive':'с переливом','Newspaper':'с газетой','Panther':'с пантерой','Paradise':'райский мотив','Parrot':'с попугаем','Patch':'с нашивкой',
 'Pixelated':'пиксели','Raven':'с вороном','Head':'с головой','Octopus':'с осьминогом','Corals':'с кораллами','Sailor':'морской мотив','Knot':'с узлом','Sakura':'с сакурой','Branch':'с ветвями','Salamander':'с саламандрой','Speedboat':'с катером','Scorpion':'со скорпионом','Scythe':'с косой','Seahorse':'с морским коньком','Sheer':'полупрозрачный','Siren':'с сиреной','Skeleton':'со скелетом','Web':'с паутиной','Swallow':'с ласточкой','Sword':'с мечом','Tigers':'с тиграми','Twin':'двойной','Outline':'контур','Pierced':'с проколом','Wolf':'с волком','Wreath':'с венком','Woodland':'лесной','Smile':'с улыбкой','Island':'острова','Wire':'проволока','Tortoise':'черепаховый',
 'Flag':'с флагом','Map':'с картой','Lashes':'','Crossbones':'с костями','Hand':'с рукой','Window':'','Frame':'оправа','Love':'с надписью «Love»','Night':'ночной мотив','Tree':'с деревом','Symbol':'со знаком','Beer':'с пивом','Princess':'с принцессой','Robot':'с роботом','Stack':'',}
SKIP = {'with','of','and','&','the','The','a','in'}
WHOLE = {
 'Dagger Through Hearts':'Сердца, пронзённые кинжалом','Flaming 8-Ball':'Горящий бильярдный шар','Four Suits':'Четыре масти','Gentleman Skull':'Череп-джентльмен','Hooked Fish':'Рыба на крючке','Liberty City':'Liberty City',
 "Man's Ruin":'Погибель мужчины','Patriot Beer':'Пиво Patriot','Sad Jester':'Грустный шут','Sin Miedo':'Sin Miedo','Vice':'Vice','JoySystem':'JoySystem','Black Munch Mas':'Чёрный, Munch Mas','American Angels':'Американские ангелы','Blue Shooting Stars':'Синий, с падающими звёздами',
 'Protecting Your Rights':'С надписью «Protecting Your Rights»','Cracked Earth':'Потрескавшаяся земля','Love Is Love':'С надписью «Love Is Love»','No Cap, Bro':'С надписью «No Cap, Bro»','Adorn Print':'С рисунком Adorn','Nails':'Гвозди','Gold Canine Panels':'Золотые накладки на клыки',
 'White, Tonight We Funk':'Белый, с надписью «Tonight We Funk»','White, Warning! Big Booty':'Белый, с надписью «Warning!»','Black, Booty Club Lover':'Чёрный, с надписью','White, Shake That Mutha':'Белый, с надписью','New Navy':'Новый тёмно-синий','Dark Blue Est. 1869':'Тёмно-синий, с надписью «Est. 1869»',
 'Satin Nola Speedboat Print':'Атлас, с катерами','Blue Tropical Huts':'Синий, с хижинами','Yellow Tropical Huts':'Жёлтый, с хижинами',"Burgundy Trouard's":"Бордовый, Trouard's",'Yellow Greco Floral':'Жёлтый, греческий цветочный узор','New Navy Satin':'Новый тёмно-синий, атлас','Gray Sweat Fleece':'Серый, флис',
 'Taupe U.S. Army':'Серо-коричневый, U.S. Army','Stockyard Design':'С рисунком скотного двора','Earthy Green Peckerwood':'Землистый зелёный, с дятлом','Flat Gray Sand Wash':'Ровный серый, варёный','Leafy Camo I Love Rednecks':'Камуфляж с листвой, с надписью','Orange Thrillbilly':'Оранжевый, Thrillbilly',
 'Princess Robot Bubblegum':'Princess Robot Bubblegum','We Are Not Alone Graphic':'С рисунком «We Are Not Alone»','Vava Voom Print':'С рисунком Vava Voom','White Criss-Cross & Lime':'Белый и лаймовый, крест-накрест','White & Green 420 Print':'Белый и зелёный, с рисунком','LMAO Graffiti':'Граффити «LMAO»',
 'Do It Anyway':'С надписью «Do It Anyway»','Fast Life':'Быстрая жизнь',"Life's a Gamble":'Жизнь — игра','Relentless Script':'Надпись «Relentless»',
}

# what is drawn, when the word names a tattoo and not a colour
DRAWN = {
 'Colored':'Цветная','Shaded':'С тенями','Outline':'Контур','Martini':'Мартини','Parrot':'Попугай','Sword':'Меч','Rose':'Роза','Butterfly Dagger':'Бабочка и кинжал',
 'Dragonfly':'Стрекоза','Spider Web':'Паутина','Stars':'Звёзды','Lotus':'Лотос','Reaper Head':'Голова Смерти','Palm Tree':'Пальма','Paradise':'Рай','Snake':'Змея','Barbed Wire':'Колючая проволока','Bulldog':'Бульдог','Dolphin':'Дельфин','Spider':'Паук','Tiger':'Тигр','Cherub':'Херувим','Winged Skull':'Крылатый череп',
 'Eastern Dragon':'Восточный дракон','Scorpion':'Скорпион','Skull & Crossbones':'Череп и кости','Reaper & Raven':'Смерть и ворон','Flail':'Кистень','Bow':'Бант','Flaming Dice':'Горящие кости','Swallow':'Ласточка','Panther':'Пантера','Crane':'Журавль','Butterfly':'Бабочка','Skull':'Череп','Anchor':'Якорь',
}

def one(text):
    """A colour's name in Russian, or None when a word of it is not known."""
    if text in WHOLE: return WHOLE[text]
    if text in PAIR: return cap(PAIR[text].lstrip('~'))
    parts = [p for p in re.split(r'\s*(?:&|,|/|\bwith\b|\band\b)\s*', text) if p]
    cols, states, tails = [], [], []
    for part in parts:
        w = part.split(); i = 0; pre = ''; had = False
        while i < len(w):
            for n in (3, 2):
                key = ' '.join(w[i:i+n])
                if len(w[i:i+n]) == n and key in PAIR: break
            else: n = 1; key = w[i]
            if n > 1:
                v = PAIR[key]
                if v[0] == '~':
                    if pre: cols.append(pre.strip(' -,')); pre = ''
                    add(tails, v[1:])
                else: cols.append(pre + v); pre = ''; had = True
            elif key in PREFIX and i + 1 < len(w) and (w[i+1] in BASE or w[i+1] in PREFIX or ' '.join(w[i+1:i+3]) in PAIR): pre += PREFIX[key]
            elif key in BASE: cols.append(pre + BASE[key]); pre = ''; had = True
            elif key in STATE: add(states, STATE[key])
            elif key in TAIL:
                if pre: cols.append(pre.strip(' -,')); pre = ''
                if TAIL[key]: add(tails, TAIL[key])
            elif key in PREFIX:
                v = {'Forest':'лесной','Desert':'пустынный','Snow':'снежный','Midnight':'полуночный','Sky':'небесный','Royal':'королевский','Ocean':'морской мотив','Light':'светлый','Dark':'тёмный','Pale':'бледный','Bright':'яркий','Deep':'тёмный','Neon':'неоновый','Fluoro':'неоновый','Fluro':'неоновый','Pastel':'пастельный','Electric':'яркий','Hot':'яркий','Dirty':'грязный'}.get(key, PREFIX[key].strip(' -,'))
                if v: add(tails, v)
            elif key in SKIP: pass
            else: return None
            i += n
    seen = []
    for c in cols:
        if c not in seen: seen.append(c)
    head = seen[0] if len(seen) == 1 else ', '.join(seen[:-1]) + ' и ' + seen[-1] if seen else ''
    bits = ([head] if head else []) + states + tails
    return cap(', '.join(bits)) if bits else None

def add(l, v):
    if v not in l: l.append(v)
def cap(s): return s[:1].upper() + s[1:]
