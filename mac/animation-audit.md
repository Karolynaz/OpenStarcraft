# Klasikinių animacijų patikra · 2026-12-20

Iš projekto šakninio katalogo paleisti `python3 mac/tools/audit_animations.py`. Duomenų katalogą galima pakeisti per `OPENBW_DATA`. Tikrinimo įrankis laikiname kataloge sukompiliuoja C++ programą. Ji įkelia duomenis per projekto įkėlimo funkciją ir perduoda scenarijus patikrai atmintyje.

| Archyvas | Scenarijai | Nenuliniai animacijų įėjimai | Unikalūs instrukcijų adresai | Komandų tipai su vykdymo šaka |
|---|---:|---:|---:|---:|
| StarDat | 342 | 1 627 | 8 052 | 58 iš 60 |
| BrooDat | 398 | 1 833 | 9 763 | 62 iš 64 |
| Patch_rt | 398 | 1 833 | 9 763 | 62 iš 64 |

Scenarijai tikrinti atskirai kiekviename archyve. Žaidimas failą ima pirmiausia iš „Patch_rt“, tada iš „BrooDat“, galiausiai iš „StarDat“. Skaičiai persidengia. Pagal šią įkėlimo tvarką visi 999 vaizdų įrašai turi kadrų ir pradinę animaciją. Įkelti 833 GRP rinkiniai.

## Vykdymo spragos

Visuose trijuose archyvuose rastos tos pačios trys vietos.

- 288 scenarijus, 2 įėjimas, adresas 1899. Komanda 0x2D neturi vykdymo šakos. Susietas vaizdas 445 „Cursor Marker“. Variklis šį objektą paslepia. „Mac“ kliente komandos žymeklis rodomas atskirai, todėl 0x2D vykdyti nereikia.
- 316 scenarijus, 0 įėjimas, adresai 1441 ir 1446. Trūksta „imguluselo“ vykdymo. Vaizdas 547 vadinasi „Archon Birth Unused“. Tai savaime nerodo, kad trūksta įprastos susijungimo animacijos.

## Piešimas

„Mac“ piešimo funkcijoje dabar yra šakos visiems 999 įrašuose aptiktiems statiniams režimams. Dinaminiai režimai 5–7 turi atskirą maskuotės piešimą. Tai negarantuoja, kad bet kurioje misijoje iškviečiami visi vaizdai.

- „Cursor Marker“ naudoja penkis archyvo kadrus po 84 ms. Laikas parinktas pagal scenarijaus „wait 1“ seką. Žymeklis rodomas patvirtinus komandą ant žemės. Taikinio punktyras sumirksi du kartus per 480 ms. Tai pasirinktas tempas, originalaus kliento laikas nematuotas.
- „Flag“ (392) yra paimamas objektas. Jam naudojamas sukūrimo metu įrašytas savininkas. „Circle Marker“ (560, 583) turi atskirą piešimo šaką. Įprasti ir punktyriniai žiedai naudoja atitinkamo dydžio grafikos rinkinius. „Set Rally Point“ lieka baltas su judančiomis rodyklėmis ir X abiem grafikos režimais.
- Neaptiktas užsimaskavęs priešas matomoje vietovėje iškraipo foną, tačiau nerodo komandos spalvų, šešėlio, žiedo, gyvybių ar žymos minižemėlapyje. Neaptiktas įsikasęs priešas slepiamas. Iškraipymas yra apytikslis.
- „mac/tests/run_tests.py“ patikros „order_markers_and_rally“ ir „flag_and_cloak“ tikrina žaidimo kadrus. Bandyta ant žemės esanti vėliava ir „Dark Templar“ su „Observer“ bei be jo. Atskirai netikrintas vėliavos nešimas ar kiekvienas maskuotės perėjimas.

3DS versijoje „nintendo3ds/source/engine.cpp“ atranka praleidžia pro filtrą režimus 0–7, 9, 10 ir 12. Iškraipymo (8) ir materializacijos blyksnio (17) sluoksniai atmetami. Maskuotei ir materializacijos tekstūrai naudojamas supaprastintas permatomumas. Ši versija nepakeista. Šaltinių kopija saugoma `mac/backups/3ds-animation-baseline-20261220.tar.gz`. Kopijoje yra 3DS source, include, Makefile bei bwgame.h, data_types.h ir data_loading.h. Tai dalinė kodo kopija be žaidimo archyvų.

## Ribos

Tikrinimo programa seka šuolius ir iškvietimus nuo animacijų įėjimų pagal variklio komandų formatus. Ji praneša apie žinomas išimtis ir baigia darbą su klaida radusi naują nepalaikomą komandą, naują neapdorotą statinį režimą ar trūkstamą pradinę animaciją. Vykdymo šakos buvimas negarantuoja teisingo laiko, pozicijos ar atspalvio. Tai statinė patikra be kadrų palyginimo su originaliu klientu.
