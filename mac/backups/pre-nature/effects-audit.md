# Vaizdo efektų patikra · Mac ir 3DS

## Kas įjungta

„Graphics → HD Effects“ išjungus, „Mac“ keičia originalios WPE paletės spalvų indeksus tik reljefe, prieš piešdamas vienetus, rūką ir sąsają. Įjungus, ant šio pagrindo piešiami papildomi HD efektai. Žemėlapio ir išsaugoto žaidimo duomenys nesikeičia.

[StarEdit techninė apžvalga](https://wiki.staredit.net/wiki/Modding_Files_Overview) aprašo originalų spalvų ciklą. Spalvų grupes parinkau pagal vietinius WPE ir VR4 duomenis. Pasirinktas 100–120 ms žingsnis yra apytikslis. Ciklo kryptis, tempas ir visos grupių ribos nepatvirtintos lyginant kadrus su originaliu klientu.

| Reljefas | Klasikinės paletės grupės | Papildomi HD efektai |
|---|---|---|
| Badlands, Jungle | 1–5, 7–13 | Bangelės, pakrančių putos |
| Ashworld | 1–5, 6–10, 11–15 | Žarijos ir pašvaistė |
| Desert | 1–13 | Dervos telkiniams paliktas spalvų ciklas |
| Twilight, Ice | 1–13, 248–254 | Atviro vandens bangos, pakrantės |
| Space Platform, Installation | Netaikoma | Vienetų ir pastatų efektai |

„HD Effects“ bandymų žemėlapyje rytinis telkinys abiem režimais rodo „Ashworld“ tekstūrą. Išjungus HD, šis specialus žemėlapis vis tiek turi papildomų piešimo sąnaudų.

## Ką dar patikrinti

Kodo peržiūra apėmė reljefą, vienetų piešimą ir sąsajos efektus. Visų misijų animacijos kadrų atskirai nelygintos.

| Prioritetas | Radinys | Patikra |
|---|---|---|
| 1 | Savų „Hallucination“ kopijų mėlynas atspalvis | „bwgame.h“ pažymi kopiją, tačiau „ui/ui.h“ funkcija „draw_sprite“ perduoda įprastą savininko spalvą. Atskiro atspalvio neradau. Palyginti kopiją ir tikrą vienetą savininko, sąjungininko ir priešo akimis. [Blizzard aprašas](https://classic.battle.net/scc/protoss/units/templar.shtml) |
| 2 | Judantis žvaigždžių fonas kosmose | „draw_world“ piešia reljefą, objektus ir rūką. Neradau „parallax/star.spk“ sluoksnių įkėlimo ir slinkimo. Patikrinti judant kamerai virš tuštumos. [SPK aprašas](https://wiki.staredit.net/wiki/Modding_Files_Overview) |
| 3 | Kai kurių efektų spalvos skirtinguose pasauliuose | „bwgame.h“ prie 9 tipo vaizdo modifikatoriaus liko pastaba apie reljefo spalvų poslinkį. „ui/ui.h“ jau taiko spalvų lentelę. Prieš taisant palyginti tą patį efektą skirtinguose pasauliuose. |
| 4 | HD ventiliatoriai ir dūmai | „hd_effects.h“ papildomos animacijos taikomos „Factory“ ir „Supply Depot“. Kitiems Terran pastatams pridedama lemputė. Tai papildomo HD režimo aprėptis. |

Šešėlių, maskuotės perėjimų, iškraipymo, švytėjimo ir Protoss materializacijos piešimas yra „ui/ui.h“. Minimapui įdiegtas perspėjimų mirksėjimas ir puolimo vietos žymėjimas. Šie efektai nėra laikomi trūkstamais vien dėl to, kad jų nėra HD faile.

## Piešimo laikas „Mac“ kompiuteryje

640 × 480, milisekundės vienam kadrui. „terrainbench“ komanda per „--script“ piešia tą pačią sceną 121 kartą kiekvienu režimu. Pateiktos medianos. „Twilight“ naudota trijų matavimų medianų mediana. Neįtrauktas simuliacijos, ekrano atnaujinimo ir laukimo laikas.

| Scena ir kameros centras | Statinis | Klasikinis | HD |
|---|---:|---:|---:|
| Twilight · expprotoss03 · 1952,832 | 0,53 | 0,63 | 11,11 |
| Ice · expzerg02 · 3776,3328 | 0,67 | 0,67 | 7,46 |
| Ashrigo · 1400,800 | 0,64 | 0,64 | 4,79 |
| HD Effects · 512,512 | 1,87 | 1,91 | 4,77 |

HD stulpelyje įskaičiuoti visi įjungti efektai. Skirtumai iki kelių šimtųjų milisekundės gali būti matavimo paklaida. Statinis režimas čia naudojamas tik matavimui.

## 3DS

„nintendo3ds/source/graphics.cpp“ funkcija „upload_terrain_tiles“ saugo jau nuspalvintas tekstūras. Vien paletės pakeitimas jų neatnaujins. Paliktas statinis reljefas. Jei vėliau bus bandomas spalvų ciklas, verta atnaujinti tik matomas tekstūras, kurios naudoja kintamus indeksus, ir palyginti kadrų laiką bei įkeltų tekstūrų kiekį. Šie „Mac“ skaičiai nėra 3DS matavimai.
