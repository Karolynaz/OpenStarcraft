# 3DS versija: kas galėtų būti patogiau be pelės

2026-12-24. Tai tik pasiūlymai, **niekas iš šio sąrašo dar nepadaryta**.
Dabartinis valdymas aprašytas [CONTROLS.md](CONTROLS.md).

## Ką daryčiau pirmiausia

1. **Kamera ant C-Stick.** Dabar vaizdas juda tik tada, kai žymeklis privestas
   prie ekrano krašto, arba bakstelėjus žemėlapį. Tai lėčiausia vieta visame
   valdyme. New 3DS turi mažąją lazdelę, ji dabar nenaudojama.
2. **Didesnis žymeklio „prilipimas“.** Dabar A pagauna vienetą per 6 taškus nuo
   jo krašto. Lazdele į mažą zergling vis tiek sunku pataikyti, tad siūlau
   10–12 taškų ir truputį sulėtinti žymeklį virš vieneto.
3. **Žymeklio greitis.** Dabar jis pastovus. Reikėtų lėtos pradžios ir
   pagreičio laikant, bei nustatymo „lėtas / vidutinis / greitas“.
4. **ZL ir ZR.** Abu laisvi. Siūlau:
   - ZR – kitas nedirbantis darbininkas (kamera nušoka prie jo);
   - ZL – kita gamybos vieta (Barracks, Gateway, Hatchery ir t. t.).

## Kombinacijos

| Dabar | Bėda | Siūlymas |
| --- | --- | --- |
| L+kryžiukas išsaugo grupę, R+kryžiukas iškviečia | iškviesti reikia daug dažniau, o spausti tenka du mygtukus | vien kryžiukas iškviečia, L+kryžiukas išsaugo; gamybos sąraše kryžiukas lieka sąrašui |
| L+A – puolimas, R+A – patruliavimas | dažniausia komanda kartu su reta, lengva supainioti | R+A – puolimas, L+A – patruliavimas |
| L+R – penktas gebėjimas | sunku paspausti netyčia nepaleidus kito | palikti tik „kitas puslapis“, gebėjimus dėti ant X / Y / L+X / L+Y |
| Tos pačios kombinacijos sąraše reiškia kita | sąraše L+B renkasi 4-ą pirkinį, o ne atšaukia | sąraše rinktis kryžiuku ir A arba lietimu |

Prieš keičiant kombinacijas verta pažaisti kelias misijas: jei prie dabartinių
jau pripratai, pakeitimas trukdys. Geriausia būtų nustatymas „Klasikinis /
Naujas“.

## Apatinis ekranas

- Komandų ženkliukai yra 36×34 taškų. Pieštuku gerai, pirštu ankšta. Galima
  padidinti lietimo plotą nedidinant paveikslėlio.
- Laikant pieštuką ant komandos parodyti jos pavadinimą ir kainą.
- Žemėlapyje su pasirinktais vienetais: laikyti L ir bakstelėti = siųsti ten.
- Rodyti, kiek darbininkų nieko neveikia.

## Kita

- Vaizdo atitolinimas jau yra: 3D slankiklis arba L+R+SELECT. Verta jį parodyti
  nustatymuose, nes dabar apie jį niekur neparašyta.
- Automatinis išsaugojimas kas kelias minutes (dabar jo nėra; išsikrovus
  baterijai partija dingsta).
- Žaidimo greičio pasirinkimas: be pelės „lėtesnis“ labai padėtų sunkiose
  misijose.
- Įsakymų eilė (Mac versijoje – Shift). Pvz., laikant ZR kiekvienas A prideda
  tašką.
- Lietuviškai išverstas tik pradinis meniu.
- Vandens ribuliavimas ir nauji Mac efektai lieka išjungti, kol pamatysi, kokia
  sparta tikroje konsolėje.

## Ką patikrinti tikroje konsolėje

Emuliatorius neparodo tikros spartos. Verta pažiūrėti:

1. didelę misiją (Protoss 8 „Countdown“, Terran 8 iš Brood War) po 10–15 min.;
2. kiek trunka misijos užkrovimas;
3. ar užrašai ant naujų mygtukų įskaitomi mažame ekrane;
4. ar atsidaro senos išsaugotos partijos.

Matavimams: START → Options → Dev Menu → **CSV: ON**. Failas atsiranda SD
kortelėje, `3ds/openbw/logs/ai-audio-benchmark.csv`.
