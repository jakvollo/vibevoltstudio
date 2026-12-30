# VibeVolt

> **Język / Language:** [English (`README.md`)](README.md) · **Polski**

**17 instrumentów · 700+ presetów · VibeVolt Bridge FX · Natywne C++20 + Blend2D · Zero web runtime**

Zagraj soczysty bas na `3003`, dołóż melodię `SH-LOL`, odpal perkusję `HEX-V` **i przepuść swoją gitarę lub wokal prosto przez rack efektów VibeVolta** — wszystko w jednym błyskawicznym, natywnym studiu. Każdy instrument możesz wysłać na osobną ścieżkę w DAW, a zewnętrzne audio zawrócić na dokładnie ten sam insert w mikserze dzięki **`VibeVolt Bridge`**.

[Co wyróżnia VibeVolt](#highlights) · [Motywy](#themes) · [Posłuchaj](#songs) · [Brzmienie i fizyka](#sound) · [Bridge i FX](#bridge) · [Modulacja](#mod) · [Start](#start) · [Techniczny bełkot](#tech)

![HEX-V · Forgebit · Signal Through Fog](docs/images/forgebit-vdsv.png)

<a id="highlights"></a>

## Dlaczego VibeVolt jest inny niż reszta

### 100% przejrzystości. 0% udawania.

Cały kod źródłowy napisało AI, pod kierunkiem i weryfikacją autora. Pomysł, funkcje, oceny brzmienia, decyzje UX i plan rozwoju pochodzą od człowieka: muzyka, nie programisty. Gdybym był programistą zdolnym napisać taki kod, nigdy nie wpadłbym na te pomysły. A, i ten tekst też napisało AI, ale myśli są moje i powstał na moje zlecenie.

### Czego jeszcze brakuje

- **`West 259` składa falę za łagodnie.** Prawdziwy układ przy `TIMBRE` brzmi dużo ostrzej. Poprawka wejdzie jako nowa rewizja, więc Twoje projekty się nie zmienią.
- **Kilka syntezatorów wymaga jeszcze poprawek.** Większość jest zbudowana na podstawie schematów i w znacznej części gotowa. Resztę dopracowujemy po kolei.
- **Znany błąd:** przy włączonym `CHN` kliknięcie innego slotu `A–D` wraca do poprzedniego. Na razie wyłącz `CHN`, żeby zmienić slot.

### Nie znaleźliśmy drugiego syntezatora, który to robi

Szukaliśmy w sieci w grudniu 2026. Jeśli znasz taki, zgłoś to w *Issues*, a poprawimy listę.

- **Wilgotność, nie tylko temperatura (`REAL ENV`)** — ustawiasz obie **osobno dla każdego instrumentu** i słyszysz, jak między zimnym studiem a rozgrzaną sceną zmienia się strój, stabilność oscylatorów i odpowiedź filtra.
- **Gotowe rytmy w każdym efekcie modulacyjnym** — chorus, ensemble, phasery, flanger, tremolo i auto-wah mogą poruszać się w rytmie `3+3+2`, `5 IN 8`, `STEP 8` albo `BOUNCE` zamiast po sinusie. Dwanaście fal, niczego nie trzeba rysować.
- **`QoL LINKS`: cztery gałki DAW, które obsługują całe studio** — jedna przechodzi przez presety, pozostałe zmieniają syntezator, sloty patternów `A–D` i łańcuch. Raz linkujesz je w DAW z gałkami kontrolera MIDI albo rysujesz automatyzację, a potem działają także przy zamkniętym oknie wtyczki. Przyciski „następny” i „poprzedni” bywają gdzie indziej, takiego kompletu nie widzieliśmy. [Jak to ustawić](docs/MANUAL.pl.md#links).
- **Motyw z jednego opisu** — wklejasz [gotowy prompt](docs/THEME_PROMPT.md) do dowolnego asystenta AI, opisujesz wygląd, dopracowujesz go po swojemu i wrzucasz do folderu gotową paczkę motywu (`.vvtheme`, z własnymi gałkami, suwakami i panelami). Wybierz asystenta, który umie uruchamiać kod i oddawać pliki; z zainstalowanym Blenderem efekt jest dużo lepszy.

### Gdzie indziej rzadkie, tutaj razem

<a id="loop"></a>

**Twoje własne wtyczki w środku toru** — między efektami VibeVolta możesz wstawić dowolny swój efekt: na instrumencie, na `MASTER` albo na `EXT IN`. Na wolnym torze miksera w DAW ustaw `Bridge (LOOP SEND)`, swoje wtyczki i `Bridge (LOOP RET)`, wszędzie z tym samym numerem BRIDGE. Potem w **FX RACK** kliknij **+ LOOP** i przeciągnij blok, gdzie chcesz. Jedna pętla na VibeVolta, z własnym wet/dry. Droga przez DAW dodaje opóźnienie jednego lub dwóch buforów audio. [Szczegóły](docs/BRIDGE.pl.md)

![Tor sygnału: syntezator, efekty, LOOP, efekty, wyjście. Pętla idzie przez Bridge LOOP SEND, Twoje VST i Bridge LOOP RET](docs/images/signal-chain.png)

- **Pętla audio na zewnątrz z `VibeVolt Bridge`** — wrzuć malutki plugin towarzyszący na dowolny kanał miksera DAW (gitara, wokal, sprzętowy synth), wpuść sygnał do osobnego, zapisywanego racka **`EXT IN` FX**, zmiksuj z syntezatorami, steruj modulacją przez **`EXT FLW`** i wypuść pełną sumę z powrotem dokładnie w tym samym miejscu łańcucha.
- **Twoja gitara wewnątrz oscylatorów (`EXT MOD`)** — gitara, głos albo perkusja moduluje oscylatory syntezatora (AM, ring, FM thru-zero) próbka po próbce. Z kartą `TON` syntezator sam trzyma swoje brzmienie albo szarpie je od nowa przy każdym Twoim uderzeniu w strunę.
- **Sześć niezależnych sekwencerów zsynchronizowanych jednym klikiem** — `SYNC STEP` jednorazowo wyrównuje grające głowice z zachowaniem lokalnego swingu i łańcuchów `A–D`. Przytrzymaj `REP`, by tworzyć żywe loopy — po puszczeniu fraza rusza dokładnie od kolejnego słyszalnego kroku.
- **Makra, które sobie nie przeszkadzają** — 128 slotów, każdy należy do swojego instrumentu, więc dwa syntezatory mogą mieć własne makro `"CHARACTER"`. LFO może poruszać makrem, a makro całą resztą.
- **Dowolna gałka, dowolne źródło, własna krzywa** — mod wheel, velocity, aftertouch kanałowy, makra, LFO i obwiednie sięgają każdej gałki w każdym instrumencie po krzywej `LIN`, `LOG` albo `EXP`. Obwiednie potrafią też podążać za głośnością albo reagować na uderzenia, w syntezatorach i w dźwięku z zewnątrz.
- **Kompresory nazwane po tym, co robią** — wyrównaj, uderz, pompuj, zgnieć albo ściana, której nic nie przekroczy. Każdy z jedną główną gałką.

### A wokół tego całe studio

- **17 instrumentów w jednej darmowej wtyczce open source** — 13 syntezatorów modelowanych na układach i 4 automaty perkusyjne, każdy z własnym panelem, sekwencerem lub arpeggiatorem, 6-blokowym rackiem FX i wyjściem stereo.
- **700+ presetów, na których da się grać** — wyrównane głośnością na podstawie pomiarów, prawie każdy z dwoma makrami i ruchem mod wheel. Najedź na preset, żeby przeczytać, co robią.
- **Brzmienia z dzieciństwa** — paczka presetów w klimacie gier: 8-bit, 16-bit, menu konsoli (`Super Dario Horse`, `Underwater Level`, `Wee Shop Bossa Keys`) i długi `Station Two Startup`. Wszystko z syntezy, bez sampli.

<a id="themes"></a>

## Nowe motywy

![West 259 · Novabit](docs/images/novabit-west259.png)

- **`Novabit`** — science fiction w detalu: ruchome fadery, tęczówkowe gniazda w patchbayu i sześciokątne pady, przez które po każdym uderzeniu przechodzi fala światła.
- **`VOLT`** (domyślny) — ciemny, czytelny, ze świecącymi obwódkami gałek w kolorze sekcji.

![MS-XX · VOLT](docs/images/volt-msxx.png)

- **`Forgebit`** — pikselowy klasyk, teraz także w opcjonalnej wersji **NEW** przełączanej jednym przyciskiem.
- **`Orbit`** — głęboki kosmos, fadery jako statki z promieniem światła.
- **`Vector`, `Plotter`, `Cockpit`, `Rawbit`** — od kreślarskiej deski po lakierowane panele z podświetlanymi klawiszami.

Kilka instrumentów ma dodatkowo własny jasny i ciemny wariant panelu.

**Chcesz własny motyw?** Wklej [gotowy prompt](docs/THEME_PROMPT.md) do dowolnego asystenta AI, opisz wygląd, a dostaniesz paczkę motywu (`.vvtheme`) z własną grafiką do wrzucenia w folder motywów. Bez programowania. Gust we własnym zakresie.

<a id="songs"></a>

## Trzy presety, jeden gotowy utwór

Wybierz tę samą nazwę na **3003**, **SH-LOL** i podanym automacie. Włącz **PLAY** na każdej partii i kliknij **SYNC STEP** na lewo od synchronizacji BPM. Trzy niezależne sekwencery zepną się razem i odegrają ośmiotaktowy aranż. Śmiało, mów, że to Twój.

| Odsłuch MP3 | Perkusja | BPM | Kolejność taktów |
|---|---|---:|---|
| [Midnight Relay](docs/audio/midnight-relay.mp3) | 9009 | 120 | A A B B C C C D |
| [Signal Through Fog](docs/audio/signal-through-fog.mp3) | HEX-V | 96 | A A B B C C D D |
| [Velvet Circuit](docs/audio/velvet-circuit.mp3) | LM‑V | 112 | A A A B C C D D |

![SH-LOL · Matrix LED · Signal Through Fog](docs/images/matrix-shlol.png)

- **Łam frazę na żywo przez `REP`.** Przytrzymaj `REP` dla pętli 1, 2, 4 lub 8 kroków. Po puszczeniu odtwarzanie płynnie wraca od kroku następującego po ostatnim usłyszanym. `SYNC BPM` kopiuje samo tempo; `SYNC STEP` wyrównuje też grające głowice z zachowaniem swingu. Pierwszeństwo ma synchronizacja z DAW.
- **Zbuduj własny zestaw perkusyjny.** Sklonuj dowolny pad `HEX-V`, zmień jego silnik głosu i rozbuduj zestaw do **16 dynamicznych padów**. Przeciągaj pady w wygodne miejsca bez zmiany przypisania MIDI i łącz je grupami choke.

<a id="sound"></a>

## Zmieniaj sam układ elektroniczny

![MS-XX · Forgebit · S&H Patchbay Droid](docs/images/forgebit-mvs20.png)

- **Rewizje układów.** Porównaj dwa charaktery filtra `MS-XX` albo przełącz przetwornik `LM-V` z 35 na chropowate 28 kHz. W `MS-XX` gałka `MOD AMT` skaluje wyłącznie połączenia patchbaya — po wypięciu kabli odcięcie filtra zostaje na miejscu.
- **Natychmiastowe warstwy (`MIDI PIN`).** Przypnij instrument do wejścia MIDI, przejdź na drugi syntezator i graj na obu jednocześnie — zwalnianie nut działa czysto nawet po odpięciu.
- **Inteligentne losowanie `RND 2.0`.** Losuj pojedynczą barwę w muzycznych zakresach dopasowanych do jej silnika, zachowując tempo, głośność i rewizję układu.
- **`VU106 Extended`.** Otwórz niezależną obwiednię filtra, dodaj drugi suboscylator, rozsuń głosy i poszerz chór BBD — wyłącz `EXT`, by wrócić do klasycznego toru.
- **`3003` stworzony pod acid na żywo.** Klasyczny krokowy `SLIDE` 60 ms (łączący nawet ostatnią nutę slotu A z początkiem B) plus osobny klawiaturowy `MIDI GLIDE` (0–500 ms) oraz jasny i grafitowy panel.

<details>
<summary>Wszystkie 17 instrumentów (tak, siedemnaście, wymknęło się spod kontroli)</summary>

- **13 syntezatorów:** `MOO-D`, `CARP 26`, `Strina`, `West 259`, `MS-XX`, `Prompt-5`, `V-Xa`, `SH-LOL`, `3003`, `XD7`, `VU106`, `X-Panda`, `HS8000`
- **4 automaty perkusyjne:** `8008`, `9009`, `LM-V`, `HEX-V`

[Presety](presets/) · [Schematy DSP](docs/SCHEMATICS.md)

</details>

<a id="mod"></a>

## Zagraj rytm samym filtrem

![West 259 · Cockpit](docs/images/cockpit-west259.png)

1. Podepnij LFO **`3+3+2`** na odcięcie filtra, przełącz na **`5 IN 8`** i przesuwaj `PHASE`. Jeden cykl obejmuje cały wzór rytmiczny.
2. Skieruj ENV w trybie **`TRANSIENT`** lub **`FOLLOW`** na głębokość LFO — napędzaj modulację uderzeniami syntezatora, nutami MIDI, krokami sekwencera, **`AUDIO FLW`** (miks przed masterem) albo **`EXT FLW`** (izolowane wejście zewnętrzne). Niezależne `SENS` i `SMOOTH` dają wszystko od ostrych szarpnięć po płynne fale.
3. Kolorowe łuki i znaczniki na pokrętłach oraz suwakach pokazują na żywo wszystkie aktywne źródła i dokładny zakres `MIN–MAX`.

![3003 · Rawbit · Signal Through Fog](docs/images/vibevos-303.png)

<a id="bridge"></a>

## Jeden rack dla syntezatorów — i dla zewnętrznego sprzętu

Każdy kanał, szyna **`EXT IN`** oraz **Master** mają własny, przestawialny **6-blokowy rack FX**. Przeciągnij `DRIVE` za `DELAY`, żeby przesterować także powtórki. W menu **`L/R`** dowolnego z **6 modeli delayu** (w tym nowego, czystego **`Digital Delay`**) ustawisz od ręki zsynchronizowane pary stereo, np. ósemkę po lewej i ósemkę z kropką po prawej.

![17 + MAIN · Forgebit](docs/images/forgebit-mixer.png)

Wrzuć **`VibeVolt Bridge`** na dowolny kanał miksera DAW i sparuj go z **`BRIDGE 1–8`** w mikserze VibeVolta:
- **`IN`** — wysyła gitarę, wokal lub sprzęt zewnętrzny do dedykowanego racka **`EXT IN` FX** i modulatora **`EXT FLW`**.
- **`OUT`** — odbiera pełny miks VibeVolta (syntezatory + przetworzone `EXT IN`) na dowolnym kanale DAW.
- **`IN+OUT`** — pełna pętla send/return dokładnie na kanale źródłowym.

Zobacz też: [Twoje własne wtyczki w środku toru](#loop).

Przełącznik **`MIXER → ALL / 1–9 / 10–17`** poszerza widok kanałów bez zmiany numeracji wyjść, a przy pracy na stemach Multi-Out wycisz zdublowaną sumę główną. [Mapa wyjść](docs/VST_MULTI_OUT.md) · [Instrukcja Bridge](docs/BRIDGE.pl.md)

<a id="start"></a>

## Pierwsze uruchomienie i skróty

- **Windows x64 VST3 + Bridge** — pobierz paczkę `Windows-x64-VST3-Host` z [Releases](https://github.com/jakvollo/vibevoltstudio/releases/latest), rozpakuj ją, zamknij DAW, uruchom `install-vst3.bat` (weryfikuje i instaluje razem `VibeVolt.vst3` oraz `VibeVoltBridge.vst3`) i odśwież listę wtyczek. Windows może się skrzywić na nieznanego wydawcę: certyfikat kosztuje, a ta wtyczka nie. *Więcej informacji → Uruchom mimo to.*
- **Standalone (Windows x64)** — uruchom `VibeVolt.exe`, DAW nie jest potrzebny. Grasz z klawiatury MIDI albo komputera (**Z–M** oraz **Q–P**), wpinasz gitarę w `EXT IN` i przypisujesz gałki kontrolera. Program otwiera się tam, gdzie skończyłeś. [Jak to działa](docs/MANUAL.pl.md#standalone).
- **[Krótka instrukcja](docs/MANUAL.pl.md)** — pierwszy dźwięk, modulacja, mikser, linki DAW i rozwiązywanie problemów.
- **Skróty:** `Shift + przeciągnięcie` precyzja · `Dwuklik` reset · `PPM` dokładna wartość / MOD · `MULTI` edycja wielu kontrolek · `Ctrl+Z / Ctrl+Y` cofnij/ponów · Globalny przełącznik tooltipów `[?]` · Język polski i angielski w Ustawieniach.

---

<a id="tech"></a>

## Techniczny bełkot

Nic z tego nie jest potrzebne, żeby hałasować. Sam autor rozumie z tego tylko część, a i tak działa.

### 1. Z czego to jest zrobione
- **100% natywne C++20 + Blend2D** — pojedyncza binarka `VibeVolt.vst3` (~13 MB) oraz lekki, bezinterfejsowy (Win32) plugin towarzyszący `VibeVoltBridge.vst3` (bez Blend2D, bez WebView2, bez silnika JS i bez zewnętrznych zależności uruchomieniowych).
- **Liniowy headroom wewnętrzny (`+18 dBFS`)** — sumowanie kanałów, instrumenty, chorus BBD, FX kanałowe/Master oraz tor DAC `XD7` zachowują liniowość powyżej `0 dBFS` z gładkim zabezpieczeniem anty-NaN/Inf (`safeAudioRail` / `safeFeedbackLimit`), co eliminuje przypadkowe przesterowanie przed suwakami.
- **Przepływ sygnału:** `17 instrumentów (+ EXT IN sidechain / Bridge IN) → 6-blokowy rack FX per kanał / EXT IN → Mikser (17 stemów stereo + suma główna) → detektor AUDIO FLW → 6-blokowy rack Master FX → MAIN / Bridge RETURN`.
- **6 modeli delayu:** `Space Vibe 201` (taśma z trzema głowicami), `Memory Van VVD` (analogowy BBD), `V3 Evoplex` (taśma z przedwzmacniaczem JFET), `2290 Duck Delay` (cichnie, gdy grasz), `Oil Container` (tak, obracający się pojemnik z olejem) i czysty `Digital Delay`. Sprzężenie zwrotne jest ograniczone, a powtórki trafiają w tempo co do próbki.

### 2. 128 makr, które się nie biją
- **Deterministyczna własność makr (`MacroSlots.h`, `MacroState.h`):** każda instancja dysponuje **128 stałymi slotami makr**, **64 LFO** i **64 ENV**. Sloty `1–8` mają stałe ID automatyki VST3, a sloty `9–128` działają wewnętrznie bez przesuwania żadnego dotychczasowego `vstId`. Właściciel jest zapisywany w presetach, historii cofnij/ponów i stanie DAW, a import presetu planuje cały remap transakcyjnie przed zmianą parametrów.
- **Podwójne detektory obwiedni:** `EXT FLW` mierzy RMS wejścia zewnętrznego przed efektami i przed `SOLO`; `AUDIO FLW` mierzy wspólny miks przed Master FX. Oba działają w trybach `FOLLOW` / `TRANSIENT` z niezależnymi `SENS` i `SMOOTH` (`0–250 ms`).
- **Dokładna matematyka rytmicznych LFO (faza `0`, 8 równych kroków na cykl):**
  - **`3+3+2`:** impulsy na krokach `1, 4, 7` (`X..X..X.`), odstępy `3, 3, 2`.
  - **`5 IN 8`:** impulsy na krokach `1, 3, 4, 6, 7` (`X.XX.XX.`), odstępy `2, 1, 2, 1, 2`.
  - Każdy aktywny impuls startuje od `1` i opada jak `(1 − u)²` (`u` = część kroku, która upłynęła); puste kroki zwracają `0`. `RATE`/`SYNC` ustawia cały cykl 8 kroków, a `PHASE` przesuwa wzór.
- **Rozszerzony zakres nut:** klawiatura ekranowa i `3003` obsługują MIDI `0–127`; kroki `SH-LOL` obsługują `1–127` (`0` = pauza, `-1` = wiązanie). Dotychczasowe skale automatyki VST3 (`24–96`) pozostają niezmienione.

### 3. Jak `VibeVolt Bridge` gada z syntezatorem
- **Transport w pamięci współdzielonej (`vst3/src/bridge/`):** 8 slotów parowania (`BRIDGE 1–8`) opartych na kolejkach lock-free (`8192` ramek stereo `float32` na kierunek). Aktywny powrót `OUT`/`IN+OUT` przełącza wskaźnik na `RETURN` i wycisza główne wyjście instrumentu dla przekazanych bloków (wyjścia Multi-Out pozostają dostępne).
- **Wymagania i ograniczenia:** obie wtyczki muszą pracować w **tym samym procesie DAW**, z tym samym próbkowaniem i buforami stereo `float32`. Opóźnienie zależy od kolejności obliczeń hosta (zwykle 1–2 bufory audio w pętli `IN+OUT`). Nie kieruj `RETURN` z powrotem na `IN`, bo się sprzęgnie, i to nie artystycznie; przy monitoringu na żywo wyłącz usypianie cichych ścieżek w DAW.
- **Panel mostka:** lekki edytor Win32 na Windows dziedziczący paletę otwartego motywu VibeVolta; na Linuksie sterowanie przez parametry hosta. Wersja Standalone nie ładuje wtyczek Bridge.

### 4. Gdzie co leży i jak to zbudować samemu

[Kod C++20](vst3/src/) · [Format presetów](docs/PRESET_FILES.md) · [Mapa wyjść](docs/VST_MULTI_OUT.md) · [Workflow CI](.github/workflows/build-vst3.yml)

- **Ustawienia:** `%APPDATA%\VibeVolt\userconfig.json`
- **Presety użytkownika:** `Documents\VibeVolt\presets\<instrument>\`
- **Paczki motywów:** `Documents\VibeVolt\themes\packs\`

*(Uwaga: `sync-presets.mjs` odtwarza katalog `presets/` — najpierw przenieś własne pliki poza ten folder.)*

```bash
# 1. Regeneracja wbudowanych zasobów (opcjonalnie po zmianach w src/state/)
node --experimental-strip-types scripts/generate-native-assets.mjs
node --experimental-strip-types scripts/sync-presets.mjs
```

```powershell
# 2. Kompilacja Windows x64 VST3 (VibeVolt + VibeVoltBridge)
cmake -S vst3 -B vst3/build -G "Visual Studio 17 2022" -A x64 -DVIBEVOLT_BUILD_SNAPSHOT_TOOL=OFF
cmake --build vst3/build --config Release --target VibeVolt VibeVoltBridge -j
```

```bash
# 3. Headless Linux/macOS UI Snapshot CLI i testy
cmake -S vst3 -B build-ui -DCMAKE_BUILD_TYPE=Release -DVIBEVOLT_BUILD_VST3=OFF
cmake --build build-ui -j
./build-ui/vibevolt-ui-snapshot ./ui-snapshots
```

---

Kod jest dostępny na [licencji GNU GPLv3](LICENSE). Muzykę stworzoną w VibeVolt możesz publikować i sprzedawać bez opłat licencyjnych. Jeśli wyjdzie z tego hit, chętnie posłucham.
