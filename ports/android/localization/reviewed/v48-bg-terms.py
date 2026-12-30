"""Reviewed Bulgarian terminology, explicit bagpipe ornament inflection by pitch.
The Scottish technique names Birl, Grip, Pele, Throw and Taorluath are transliterated, not equated to other ornaments. Notes use standard Bulgarian solfege names.
"""
import import_catalogs as c
from pathlib import Path
# These whole-label translations were manually reviewed.
literal={
'%1/%2 time':'Размер %1/%2', 'Always hide':'Винаги скривай','Always show':'Винаги показвай','Birl':'Бирл','Blue':'Синьо','Bottom note':'Най-ниска нота','Break multi-measure rest':'Прекъсване на многотактовата пауза','By interval':'По интервал','Chord Symbol':'Акорден символ','Chord symbol':'Акорден символ','Chord symbols':'Акордни символи','Create key signature':'Създаване на ключови знаци','Create system from selection':'Създаване на система от селекцията','Create time signature':'Създаване на тактов размер','D throw':'Троу на ре','Dark':'Тъмна','Don\'t hide empty staves in first system':'Не скривай празните петолиния в първата система','Don’t hide empty staves in first system':'Не скривай празните петолиния в първата система','Dotted barline':'Пунктирана тактова черта','Double grace':'Двоен форшлаг','Downprall line':'Линия на мордент надолу','Even page margins':'Полета на четните страници','Export':'Експортиране','First page number:':'Номер на първата страница:','Flag style':'Стил на флагчетата','Green':'Зелено','Grip':'Грип','Half D throw':'Половин троу на ре','Half heavy D throw':'Половин тежко троу на ре','Heavy D throw':'Тежко троу на ре','Hidden':'Скрито','Horizontal':'Хоризонтално','Inch (in)':'Инч (in)','Instrument names':'Имена на инструментите','Jazz':'Джаз','Key':'Тоналност','Light':'Светла','Measure number mode:':'Режим на номерация на тактовете:','Measures per system':'Тактове на система','Millimeter (mm)':'Милиметър (mm)','Note-anchored line':'Линия, закрепена към нота','Odd page margins':'Полета на нечетните страници','Open recent':'Отваряне на скорошни файлове','Play Repeats':'Възпроизвеждане на повторенията','Play repeats':'Възпроизвеждане на повторенията','Playback setup':'Настройка на възпроизвеждането','Portrait':'Портретна','Prallprall line':'Линия на двоен горен мордент','Preferences':'Предпочитания','Preferences…':'Предпочитания…','Red':'Червено','Reset all formatting':'Нулиране на цялото форматиране','Reset all formatting?':'Нулиране на цялото форматиране?','Reset all page settings to default':'Възстановяване на стандартните настройки на страницата','Save As…':'Запазване като…','Search':'Търсене','Search:':'Търсене:','Search: ':'Търсене: ','Search…':'Търсене…','Show empty staves':'Показване на празните петолиния','Staff Type':'Тип петолиние','Staff Type…':'Тип петолиние…','Staff space (sp):':'Междулиние (sp):','Staff type':'Тип петолиние','Taorluath':'Таорлуат','Tools':'Инструменти','Top note':'Най-висока нота','Tremolos':'Тремоло','Tuplets':'Неправилни ритмични групи','Unit':'Мерна единица','Upprall line':'Линия на мордент нагоре',
'Choral':'Хорова музика','Common':'Обичайни','Early Music':'Старинна музика','Electronic Music':'Електронна музика','Free Reed':'Свободно трептящи пластинки','Percussion - Marching':'Ударни — маршови','Percussion - Pitched':'Ударни — с определена височина','Percussion - Unpitched':'Ударни — без определена височина','Piccolo':'Пиколо','Pop/Rock':'Поп/рок','Vocals':'Вокали','Woodwinds':'Дървени духови','World Music':'Световна музика',
}
notes={'B':'си','C':'до','D':'ре','E':'ми','F':'фа','high A':'горно ла','high G':'горно сол','low A':'долно ла','low G':'долно сол'}
# Complete technique definitions, reviewed in Bulgarian as distinct forms.
patterns={
'Double strike on ':'Двоен удар на ','Doubling on ':'Удвояване на ','G grace note double strike on ':'Двоен удар с форшлаг сол на ','G grace note grip on ':'Грип с форшлаг сол на ','G grace note on ':'Форшлаг сол на ','G grace note triple strike on ':'Троен удар с форшлаг сол на ','Half double strike on ':'Половин двоен удар на ','Half doubling on ':'Половин удвояване на ','Half grip on ':'Половин грип на ','Half pele on ':'Половин пеле на ','Half strike on ':'Половин удар на ','Half triple strike on ':'Половин троен удар на ','Pele on ':'Пеле на ','Single grace ':'Единичен форшлаг ','Thumb double strike on ':'Двоен удар с палец на ','Thumb doubling on ':'Удвояване с палец на ','Thumb grace note pele on ':'Пеле с форшлаг с палец на ','Thumb grip on ':'Грип с палец на ','Thumb strike on ':'Удар с палец на ','Thumb triple strike on ':'Троен удар с палец на ','Triple strike on ':'Троен удар на ',
}
rows=c.read_map(); miss=c.collect_locale(rows,'bg')[4]
lines=['domain|source|bg|en_US']
for row in miss:
 s=row['source']; value=literal.get(s)
 if value is None:
  hits=[(p,t) for p,t in patterns.items() if s.startswith(p) and s[len(p):] in notes]
  assert len(hits)==1,(s,hits)
  p,t=hits[0];value=t+notes[s[len(p):]]
 assert c.valid_supplement(s,value),(s,value)
 lines.append(row['domain']+'|'+s.replace('|','§')+'|'+value.replace('|','§')+'|')
Path('reviewed/v48-bg-final-native.txt').write_text('\n'.join(lines)+'\n',encoding='utf8')
print(len(lines)-1)
