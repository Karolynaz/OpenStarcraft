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

- 288 scenarijus, 2 įėjimas, adresas 1899. Komanda 0x2D neturi vykdymo šakos. Susietas vaizdas 445 „Cursor Marker“. Pradžioje variklis šį objektą paslepia. „Mac“ pelės žymeklį piešia atskirai. Reikėtų vizualiai patikrinti komandos vietos indikatorių.
- 316 scenarijus, 0 įėjimas, adresai 1441 ir 1446. Trūksta „imguluselo“ vykdymo. Vaizdas 547 vadinasi „Archon Birth Unused“. Tai savaime nerodo, kad trūksta įprastos susijungimo animacijos.

## Piešimas

„Mac“ bendroji „draw_image“ funkcija tiesiogiai neapdoroja 23 iš 999 įrašų. 20 jų yra pažymėjimo apskritimai. Įprasti apskritimai piešiami atskirai per „draw_selection_circle“. Atskirai tikrintini punktyriniai apskritimai, „Flag“ (392) ir „Circle Marker“ (560, 583). Dinaminiams maskuotės režimams 5–7 taip pat nėra tiesioginių šakų. Reikia nustatyti, ar žaidime jie pasiekia piešimą.

3DS versijoje „nintendo3ds/source/engine.cpp“ atranka praleidžia pro filtrą režimus 0–7, 9, 10 ir 12. Iškraipymo (8) ir materializacijos blyksnio (17) sluoksniai atmetami. Maskuotei ir materializacijos tekstūrai naudojamas supaprastintas permatomumas. Ši versija nepakeista. Šaltinių kopija saugoma `mac/backups/3ds-animation-baseline-20261220.tar.gz`. Kopijoje yra 3DS source, include, Makefile bei bwgame.h, data_types.h ir data_loading.h. Tai dalinė kodo kopija be žaidimo archyvų.

## Ribos

Tikrinimo programa seka šuolius ir iškvietimus nuo animacijų įėjimų pagal variklio komandų formatus. Ji praneša apie žinomas išimtis ir baigia darbą su klaida radusi naują nepalaikomą komandą, naują neapdorotą statinį režimą ar trūkstamą pradinę animaciją. Vykdymo šakos buvimas negarantuoja teisingo laiko, pozicijos ar atspalvio. Tai statinė patikra be kadrų palyginimo su originaliu klientu.
