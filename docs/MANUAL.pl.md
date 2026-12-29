# VibeVolt: krótka instrukcja

[English](MANUAL.md)

## Instalacja (Windows 10/11, 64-bit)

1. Zamknij DAW.
2. Rozpakuj paczkę i uruchom `install-vst3.bat` albo sam skopiuj `VibeVolt.vst3` i `VibeVoltBridge.vst3` do `C:\Program Files\Common Files\VST3`.
3. Włącz DAW i przeskanuj wtyczki. Plik trafia do `C:\Program Files\Common Files\VST3`.

Windows może pokazać komunikat „System Windows ochronił ten komputer”, bo pliki nie mają płatnego podpisu cyfrowego. Wybierz **Więcej informacji**, a potem **Uruchom mimo to**. Jeśli wolisz tego nie robić, możesz zbudować wtyczkę samodzielnie ze źródeł z tego repozytorium.

Odinstalowanie: *Ustawienia → Aplikacje → VibeVolt*. Po instalacji plikiem `.bat` usuń `VibeVolt.vst3` z folderu podanego wyżej.

## Pierwszy dźwięk

1. Wstaw VibeVolta na ścieżkę instrumentu. Instrument wybierasz u góry po lewej, a obok niego preset.
2. Graj z klawiatury MIDI albo klawiszami na ekranie.
3. Najedź na dowolną gałkę, żeby przeczytać, co robi. `?` w górnym pasku włącza i wyłącza te podpowiedzi.

## Sterowanie

| Zrób to | Aby |
|---|---|
| Przeciągnij, `Shift` + przeciągnij | zmienić wartość, zmienić ją dokładnie |
| Dwuklik | wrócić do wartości domyślnej |
| Prawy przycisk | wpisać dokładną wartość, dodać modulację, wylosować |
| `Ctrl+Z`, `Ctrl+Y` | cofnąć, ponowić |

Wpisuj wartości tak, jak pokazuje je gałka: `250 ms`, `1,2 s`, `440 Hz`, `-6 dB`, `1/8` albo `50%`. Sama liczba na gałce czasu oznacza milisekundy.

## Presety

- Najedź na preset, żeby zobaczyć, co robią w nim **mod wheel** i **makra**. Część presetów ma też opis.
- Przy włączonym `ALL` wyszukiwarka przeszukuje wszystkie instrumenty. `bass; lead` znajdzie jedno lub drugie.
- Prawie każdy preset fabryczny ma dwa makra. Środkowa pozycja to oryginalne brzmienie.
- Własne presety zapisują się w `Dokumenty\VibeVolt\presets`.

## Modulacja (`MOD`)

Kliknij gałkę prawym przyciskiem i wybierz źródło albo otwórz `MOD` i tam wskaż cel. Źródła to mod wheel, velocity, makra, LFO i obwiednie. Celem może być także makro lub mod wheel, więc jedno LFO poruszy przez makro kilka gałek naraz.

Każda trasa ma przycisk krzywej. `LIN` działa równo. `LOG` robi najwięcej na początku ruchu, `EXP` na końcu. Jeśli gałka rusza się dopiero pod koniec mod wheela, wybierz `LOG`.

## Mikser i efekty

- Każdy instrument ma własny kanał. `SYNTH` to poziom przed efektami, a fader to poziom po nich.
- Każdy kanał i master mają w `FX RACK` sześć bloków: drive, modulację, delay, reverb, EQ i kompresor. Kolejność zmieniasz, przeciągając nazwy w łańcuchu sygnału.
- `MOD` ma dziewięć modeli. **Tremolo / Auto-Pan** przechodzi w auto-pan gałką `SPREAD`. **Auto-Wah** reaguje na grę, a z włączonym `BPM` na tempo. **Rotary Speaker** rozpędza się i zwalnia stopniowo, gdy ruszasz `SPEED`.
- Lista obok modelu `MOD` wybiera falę, która porusza efektem. `CLASSIC` to własny ruch układu, reszta to fale znane z `MOD → LFO`. Rotary Speaker nie ma wyboru fali, a Auto-Wah używa jej tylko z włączonym `BPM`.
- Kompresory według celu: **V-Bus VCA** skleja miks, **LA-VA Opto** jest łagodny dla wokalu i padów, **V176 FET** szybki i ostry. Proste modele mają jedną gałkę `AMOUNT` i same wyrównują głośność: **Smooth Leveler** wyrównuje nuty, **Punch** dodaje uderzenia, **Dance Pump** oddycha z rytmem, **Dust Crusher** zgniata wszystko. **Brickwall Limiter** nie wypuszcza dźwięku ponad `CEILING`.
- **Shimmer** ma przycisk `ROOM / VOICES`. `VOICES` ustawia wysokość obu głosów, ich proporcje, głośność, jasność i `BLOOM`, dzięki któremu ogon się wspina.
- Każdy instrument może trafić na osobną ścieżkę w DAW: [mapa wyjść](VST_MULTI_OUT.md).

## Dźwięk z zewnątrz

Wyślij ścieżkę na sidechain VibeVolta. Pojawi się jako `EXT IN` z własnymi efektami. W `MOD → EXT MOD` ten sam sygnał może modulować oscylatory (AM, ring, FM). Gotowe przykłady znajdziesz, wpisując `EXT` w wyszukiwarkę presetów.

<a id="links"></a>

## `QoL LINKS`: sterowanie VibeVoltem z DAW

1. Otwórz *Ustawienia → LINKI MIDI / DAW*.
2. Rusz tam kontrolką, którą chcesz przypisać, na przykład `PRESET`.
3. W DAW przypisz ostatnio ruszony parametr do gałki kontrolera. FL Studio: *Tools → Last tweaked → Link to controller*, potem pokręć gałką.

| Kontrolka | Co robi |
|---|---|
| `PRESET` | gałka przez wszystkie presety bieżącego syntezatora, w kolejności z listy |
| `PRESET +1`, `PRESET -1` | jedno naciśnięcie to jeden preset; na przycisk lub pad |
| `SYNTH` | zmienia instrument |
| `SLOT A-D`, `ŁAŃCUCH` | slot patternu, włączenie łańcucha |
| `MOTYW +1`, `MOTYW -1` | następny lub poprzedni wygląd |

Działają przy zamkniętym oknie wtyczki, poza motywami. Możesz je też narysować jako automatyzację, więc jedna ścieżka zmieni presety w trakcie utworu.

## Pitch bend

Zakres przychodzi z DAW, w VibeVolcie niczego nie ustawiasz. *Ustawienia* pokazują, co przysłał DAW. Bez tej informacji zakres wynosi ±2 półtony.

FL Studio: kliknij zębatkę w oknie wtyczki, otwórz *Settings → MIDI*, włącz **Send pitch bend range** i wpisz tę samą liczbę, którą kanał ma w `RANGE`.

<a id="standalone"></a>

## Bez DAW

Uruchom `VibeVolt.exe`. Jest w nim wszystko to, co we wtyczce, i trzy menu:

- **Plik** — nowa sesja, otwieranie i zapis. Ostatnia sesja wraca sama po uruchomieniu programu.
- **Audio** — wyjście, bufor i wejście na `EXT IN`, na przykład gitara. Mniejszy bufor to mniejsze opóźnienie między klawiszem a dźwiękiem. Jeśli nadal jest za duże, włącz **Tryb wyłączny**: opóźnienie jest wtedy najmniejsze, ale inne programy milkną.
- **MIDI** — które klawiatury grają. Żeby przypisać gałkę kontrolera, rusz czymś w VibeVolcie, wybierz **Przypisz kontroler do…** i zakręć gałką. Działa to także z `QoL LINKS`.

Program korzysta ze zwykłego audio Windows, nie z ASIO. Nie ma transportu, więc tempo ustawiasz w górnym pasku. Instrumenty mają jedno wspólne wyjście stereo.

Jeśli w menu **Plik** widać *Windows blokuje zapis presetów*, ochrona przed ransomware nie wpuszcza programu do folderu Dokumenty. Po kliknięciu przeczytasz, jak na to pozwolić. Sesje zapisują się niezależnie od tego, w `%LOCALAPPDATA%\VibeVolt`.

## Gdy coś nie działa

| Problem | Sprawdź |
|---|---|
| Nie ma dźwięku | `VOLUME`, `SYNTH` oraz wyciszenie i solo w mikserze |
| Dźwięk wisi | `PANIC` obok klawiatury |
| Trzaski | większy bufor audio w DAW albo w menu **Audio** programu bez DAW |
| Pitch bend zatrzymuje się za wcześnie albo skacze | zakres w DAW, patrz *Pitch bend* wyżej |
| Wtyczka jest na liście dwa razy | stara kopia w `%LOCALAPPDATA%\Programs\Common\VST3`, usuń ją |

Problemy zgłaszaj w zakładce *Issues* repozytorium. Podaj DAW, wersję VibeVolta (*Ustawienia*, na dole) i kroki, które prowadzą do problemu.
