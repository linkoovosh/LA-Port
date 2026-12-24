import re,collections,sys
P={0:[('Long Sleeve T-Shirt|Long Sleeve Top|Long Sleeve|Longsleeve','long','Лонгсливы'),('Tank Top|Tank|Cami|Neck','tank','Майки'),('Crop Top|Bustier|Corset|Bralette','crop','Кроп-топы'),('Jersey','jersey','Джерси'),('T-Shirt|Tee|Shirt','tee','Футболки'),('Top','top','Топы'),('','other','Другое')],
1:[('Jersey','jersey','Джерси'),('Blouse|Top|Shrug','blouse','Блузки'),('','shirt','Рубашки')],
2:[('Sweater','sweater','Свитеры'),('','sweatshirt','Свитшоты')],
4:[('Blazer','blazer','Пиджаки'),('Windbreaker','windbreaker','Ветровки'),('Bomber|Bomber Jacket','bomber','Бомберы'),('Denim Jacket|Jean Jacket','denim','Джинсовки'),('Leather Jacket','leather','Кожаные куртки'),('','jacket','Куртки')],
10:[('Jeans','jeans','Джинсы'),('Cargos|Cargo Pants','cargo','Карго'),('Joggers|Sweatpants|Track Pants','sport','Спортивные'),('Leggings','leggings','Леггинсы'),('Chinos','chinos','Чиносы'),('','pants','Брюки')],
11:[('Cutoffs|Denim Shorts|Jean Shorts','denim','Джинсовые'),('Cargos|Cargo Shorts','cargo','Карго'),('','shorts','Шорты')],
15:[('Boots','boots','Ботинки'),('Sandals|Slides|Flip Flops|Flip-Flops|Flops','sandals','Сандалии и шлёпанцы'),('Stilettos|Heels|Pumps','heels','Каблуки'),('Loafers|Oxfords|Brogues|Flats|Espadrilles','classic','Туфли'),('High Tops|Hi-Tops|Low Tops|High-Tops|Low-Tops|Sneakers|Runners|Trainers|Slip-Ons|Tops|High|Low|Elite|Basics|Customs|Origins|Tennis Shoes|Running Shoes|Athletic Shoes|Skate Shoes|Strife 90|Strife 360|Scribble','sneakers','Кроссовки и кеды'),('','other','Другая обувь')],
17:[('Beanie','beanie','Шапки'),('Visor','visor','Козырьки'),('Headband|Headscarf|Bandana','band','Повязки и платки'),('Bucket Hat','bucket','Панамы'),('Cowboy Hat','cowboy','Ковбойские'),('Cap','cap','Кепки'),('Hat','hat','Шляпы'),('','other','Другое')],
19:[('Bandana|Headscarf|Gaiter|Wrap','cloth','Платки'),('Respirator','respirator','Респираторы'),('','mask','Маски')],
20:[('Aviators|Navigators','aviator','Авиаторы'),('','shades','Солнечные')],
22:[('Pendant','pendant','Подвески'),('Choker','choker','Чокеры'),('','chain','Цепочки')],
}
def esc(s): return ''.join(chr(b) if b<128 else '\\x%02X'%b for b in s.encode())
o=['// Made by tools/parts.py: how a kind of clothes is parted in the window. The longer ending stands before the shorter one.\r\n','constexpr Part PARTS[] = {\r\n']
for k,v in P.items():
  for ends,i,ru in v:
    for e in ends.split('|'): o.append('    {%d, "%s", "%s", "%s"},\r\n'%(k,e,i,esc(ru)))
o.append('};\r\n')
open('piece_parts.inc','w',newline='',encoding='ascii').write(''.join(o))
open('service_pieces.inc','w',newline='',encoding='ascii').write('// Pieces of the services\' uniforms that no owner and no mesh tells (read in the game by a probe). None is known yet.\r\nconst std::vector<uint32_t> SERVICE_PIECES = {};\r\n')
t=open('wardrobe.inc',encoding='utf-8').read()
i=t.index('STR['); STR=re.findall(r'"((?:[^"\\]|\\.)*)"',t[i:t.index('};',i)])
i=t.index('PIECES[6311]'); R=re.findall(r'\{0x([0-9A-F]+)U, (\d+), (\d+), (\d+), (\d)',t[i:t.index('};',i)])
for k,v in P.items():
  c=collections.Counter();oth=collections.Counter()
  for h,cat,n,va,s in R:
    if int(cat)!=k: continue
    nm=STR[int(n)]; got=None
    for ends,i_,ru in v:
      if got: break
      for e in ends.split('|'):
        if e=='' or nm.endswith(e): got=i_;break
    c[got]+=1
    if got in('other','top'): oth[nm]+=1
  print(k,dict(c),[x for x,_ in oth.most_common(14)])
