# Vaizdo efektų patikra · Mac ir 3DS

## Kas įjungta

„Graphics → HD Effects“ išjungus, „Mac“ keičia originalios WPE paletės spalvų indeksus tik reljefe, prieš piešdamas vienetus, rūką ir sąsają. Įjungus, ant šio pagrindo piešiami papildomi vandens, lavos, ledo, sniego, smėlio, augmenijos ir „creep“ efektai. Žemėlapio ir išsaugoto žaidimo duomenys nesikeičia.

[StarEdit techninė apžvalga](https://wiki.staredit.net/wiki/Modding_Files_Overview) aprašo originalų spalvų ciklą. Spalvų grupes parinkau pagal vietinius WPE ir VR4 duomenis. Pasirinktas 100–120 ms žingsnis yra apytikslis. Ciklo kryptis, tempas ir visos grupių ribos nepatvirtintos lyginant kadrus su originaliu klientu.

| Reljefas | Klasikinės paletės grupės | Papildomi HD efektai |
|---|---|---|
| Badlands, Jungle | 1–5, 7–13 | Bangelės, pakrančių putos, vėjas pievose ir lajose |
| Ashworld | 1–5, 6–10, 11–15 | Žarijos ir pašvaistė |
| Desert | 1–13 | Smėlio pustymas kopose. Dervai paliktas klasikinis spalvų ciklas |
| Ice | 1–13, 248–254 | Atviro vandens bangos, pakrantės, ledo atspindžiai, sniego pustymas ir medžių judėjimas |
| Twilight | 1–13, 248–254 | Atviro vandens bangos, pakrantės ir medžių judėjimas |
| Space Platform | Netaikoma | Medžių judėjimas |
| Installation | Netaikoma | Netaikoma |

Sniegą pusto tokie pat kintamo stiprumo gūsiai kaip dykumoje. Kas 12 s vėjas vieną kartą sustiprėja 3,4–5 sekundėms. Pustymas matomas ant šviesaus sniego, ledo plotuose lieka blyksniai.

Melsvo ledo briaunos (6 ir 7 grupės) sužimba 1,05–1,75 s. Kiekvienas 64 × 64 taškų plotas turi savo 6,5–10,1 s ciklą. Blyksnio vieta ir pradžios laikas cikle kinta. Patikrai tinka „The Quest for Uraj“ šiaurės rytai (2432, 320).

„HD Effects“ bandymų žemėlapyje rytinis telkinys abiem režimais rodo „Ashworld“ tekstūrą. Išjungus HD, šis specialus žemėlapis vis tiek turi papildomų piešimo sąnaudų.

## Mineralai

Įjungus „HD Effects“, visų trijų tipų telkiniuose protarpiais pašviesėja mėlynos kristalų briaunos. Šviesa per 1,8–2,6 s sustiprėja ir išnyksta. Kiekvienas telkinys turi savo 8,5–13,6 s ciklą ir kintantį pradžios laiką. Efektas naudoja esamo kadro siluetą, todėl mažėjant mineralų kiekiui seka likusius kristalus. „mineral_glow“ tikrina visas tris formas bandymų žemėlapyje.

## Vėjas ir pelenai

„Homeland“ (352, 1664) matyti, kaip per pievą nusirita dvi nevienodos bangos. Kiekvienoje vietoje gūsis trunka 3,2–4,6 sekundės. Lajos sureaguoja maždaug po 140 ms, o kamienų apačia nejuda. „The New Dominion“ (1024, 1024) virš sauso grunto ir lavos kyla pelenai. Bandymų žemėlapyje jie matomi virš rytinės įlankos. Šiuos efektus tikrina „vegetation_and_ash“.

## HD smėlis

Dykumoje gūsis trunka 3,4–5 sekundes. Tarp gūsių viršūnių praeina maždaug 8–16 sekundžių. Vėjas tolygiai pagreitėja iki 1,4–1,59 pradinio greičio ir vėl nurimsta. Smėlio juostos tuo metu tampa 17–25 % ryškesnės. Juostos pamažu atsiranda ir išnyksta skirtingu metu. Jos juda žemėlapio koordinatėmis ir seka kopų spalvas pakraščiuose. „desert_sand“ testas lygina kadrus „Brood War“ Terran 4 misijos pietryčiuose, ties (3648, 3744).

## HD „creep“

Visuose pasauliuose su „creep“ tekstūra jos raštas pasislenka iki 1,90 pikselio horizontaliai ir 1,41 vertikaliai. Bangos juda 15 % lėčiau nei „CreepCalm“ versijoje. Judėjimas skaičiuojamas pagal pasaulio koordinates, kraštuose silpnėja. Nėra papildomo spalvos ar šviesumo ciklo. „HD Effects“ žemėlapyje efektas geriausiai matomas tarp „Gateway“ ir „Hatchery“, žemiau pastatų. Automatinis testas „hd_creep_motion“ lygina du kadrus abiem režimais.

## Klasikiniai efektai abiem režimais

- „Space Platform“ fone piešiami penki [SPK](https://wiki.staredit.net/wiki/Modding_Files_Overview) sluoksniai iš žaidimo archyvo. „space_parallax“ testas tikrina dviejų sluoksnių poslinkius paslinkus kamerą 64 pikseliais. Greičiai parinkti apytiksliai.
- [Savų haliucinacijų](https://classic.battle.net/scc/protoss/units/templar.shtml) įprastiems vaizdams taikomas mėlynas atspalvis pagal reljefo paletę. Patikrinta su bandomajame žemėlapyje pažymėtu kariu. Atspalvis apytikslis. Kitų žaidėjų perspektyvos ir visi maskuotės perėjimai atskirai netikrinti.
- „ui/ui.h“ jau įkelia atskiras ugnies ir sprogimų PCX lenteles pagal reljefą ir naudoja „color_shift“. Visų animacijų kadrai su originaliu klientu nelyginti.
- Pašalinti papildomi HD dūmai, ventiliatoriai, lemputės, liekanos, degimas, ankstesnis kristalų ir pastatų švytėjimas bei ankstesnis „creep“ pulsavimas. Išliko žaidimo duomenyse numatytos animacijos.

Šešėlių, maskuotės perėjimų, iškraipymo, švytėjimo ir Protoss materializacijos piešimas yra „ui/ui.h“. Minimapui įdiegtas perspėjimų mirksėjimas ir puolimo vietos žymėjimas. Šie efektai nėra laikomi trūkstamais vien dėl to, kad jų nėra HD faile.

## Piešimo laikas „Mac“ kompiuteryje

Matavimai prieš įjungiant HD „creep“. 640 × 480, milisekundės vienam kadrui. „terrainbench“ komanda per „--script“ piešia tą pačią sceną 121 kartą kiekvienu režimu. Pateiktos medianos. „Twilight“ naudota trijų matavimų medianų mediana. Neįtrauktas simuliacijos, ekrano atnaujinimo ir laukimo laikas.

| Scena ir kameros centras | Statinis | Klasikinis | HD |
|---|---:|---:|---:|
| Twilight · expprotoss03 · 1952,832 | 0,53 | 0,62 | 10,96 |
| Ice · expzerg02 · 3776,3328 | 0,71 | 0,65 | 7,47 |
| Ashrigo · 1400,800 | 0,57 | 0,65 | 4,49 |
| HD Effects · 512,512 | 1,63 | 1,70 | 3,39 |

HD stulpelyje įskaičiuoti visi įjungti efektai. Skirtumai iki kelių šimtųjų milisekundės gali būti matavimo paklaida. Statinis režimas čia naudojamas tik matavimui.

## 3DS

„nintendo3ds/source/graphics.cpp“ funkcija „upload_terrain_tiles“ saugo jau nuspalvintas tekstūras. Vien paletės pakeitimas jų neatnaujins. Paliktas statinis reljefas. Jei vėliau bus bandomas spalvų ciklas, verta atnaujinti tik matomas tekstūras, kurios naudoja kintamus indeksus, ir palyginti kadrų laiką bei įkeltų tekstūrų kiekį. Šie „Mac“ skaičiai nėra 3DS matavimai.

## Orai

„Graphics → Weather Effects“ įjungta pagal nutylėjimą ir veikia nepriklausomai nuo „HD Effects“. Norint palikti vien klasikinius efektus, reikia išjungti abu jungiklius. Orai nekeičia žaidimo simuliacijos, matomumo taisyklių ar išsaugotų partijų.

| Aplinka | Vaizdas |
|---|---|
| Badlands | Debesų šešėliai ir retas silpnas lietus |
| Jungle | Šešėliai, rūkas, liūtis ir tolimas žaibo blyksnis |
| Twilight | Violetinis rūkas, debesų šešėliai ir lietus |
| Desert | Debesų šešėliai ir smėlio audra |
| Ice | Debesų šešėliai, snygis ir pūga |
| Ashworld | Ore sklandantys pelenai ir virš lavos kylantys dūmai |
| Space Platform | Lėtai judančios dulkės žvaigždžių fone |
| Installation | Garų kamuolėliai virš grindų grotelių |

„HD Effects.chk“ orų ciklas trunka 48 sekundes. Įprastuose lauko žemėlapiuose ciklas trunka 185 sekundes, o „Badlands“ aplinkoje 265 sekundes. Kritulių stiprumas ir trukmė kinta. Lašai ant žemės palieka purslus, vandenyje pasklinda ratilai. Garsas nekeičiamas.

Testas „weather_worlds“ lygina visų aštuonių aplinkų kadrus išjungus HD efektus. „terrainbench 55000“ matuoja piešimo trukmę nuo 55-os animacijos sekundės.
