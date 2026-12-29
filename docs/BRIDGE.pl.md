# VibeVolt Bridge

## Instalacja na Windows x64

1. Zamknij DAW. Rozpakuj cały ZIP z wydania.
2. Uruchom `install-vst3.bat`. Sprawdza obecność obu plików, przygotowuje oba w tym samym katalogu VST3 i sprawdza ich rozmiary. Przy pierwszej instalacji bez prawa zapisu w katalogu systemowym korzysta z katalogu użytkownika. Jeśli aktualizacja wymaga uprawnień, zamknij DAW i uruchom BAT jako administrator. Po błędzie aktualizacji ponów instalację całej pary. Nie instaluj pojedynczego pliku z innego wydania.
3. Po skanowaniu wtyczek dodaj **VibeVolt** jako instrument i **VibeVolt Bridge** jako efekt stereo na insercie miksera. To dwa różne identyfikatory VST3.
4. Najpierw otwórz mikser instrumentu. Odczytaj **BRIDGE 1–8**. W oknie efektu wybierz tryb, potem ten sam numer. Podkreślenie oznacza aktywną instancję. OFF i BYPASS przepuszczają oryginalny sygnał. Po ponownym wczytaniu sesji sprawdź numery, bo przydział w instrumencie zależy od kolejności aktywacji.

## Routing

| Tryb efektu | Co się dzieje przy aktywnym połączeniu |
| --- | --- |
| IN | Wysyła sygnał insertu do EXT IN. Wycisza lokalny sygnał za efektem, aby uniknąć dublowania. Wynik wychodzi z VibeVolta lub osobnego OUT. |
| OUT | Zastępuje sygnał insertu sumą po Master FX. Najlepiej użyć pustego kanału. |
| IN+OUT | Wysyła sygnał insertu i zastępuje go powrotem pełnej sumy wraz z instrumentami. |

Na numer przypada jeden nadawca i jeden odbiorca. IN+OUT zajmuje oba kierunki.
Gdy działa powrót, wskaźnik zmienia się na **RETURN**. Główne wyjście instrumentu jest automatycznie wyciszane dla bloków przekazanych do odbiorcy. Wyjścia poszczególnych instrumentów pozostają dostępne. Nie kieruj RETURN z powrotem na wejście IN. Zacznij przy małej głośności bez dodatkowych wysyłek i bez równoległego miksowania stemów.

## FX LOOP — efekty z DAW wewnątrz toru VibeVolta

1. Na **wolnym** insercie miksera ułóż: **Bridge (LOOP SEND)** → Twoje efekty → **Bridge (LOOP RET)**. Obie instancje dostają ten sam numer BRIDGE co instrument.
2. W VibeVolcie otwórz **FX RACK** (instrument, MASTER albo EXT IN) i kliknij **+ LOOP**. W **Signal Chain** pojawia się blok **EXT LOOP**, który można przeciągać między pozostałe.
3. Blok zielony: obie końcówki połączone. **LOOP 1/2**: brakuje jednej. **LOOP OFF**: brak obu. Bez pełnej pary sygnał przechodzi bez zmian.

- Jedna pętla na instancję VibeVolta; stan (rack i pozycja) zapisuje się w projekcie, nie w presetach instrumentów. **BYPASS** racka wyłącza też pętlę.
- `LOOP RET` celowo daje ciszę na własnym torze. Ustaw efekty w pętli na 100% wet tylko wtedy, gdy chcesz brzmienia typu send.
- Okienko procentowe na klocku **LOOP** w `Signal Chain` to wet/dry (100% = tylko powrót). Kliknij i wpisz 0–100 (Enter) albo kręć kółkiem; dwuklik przywraca 100%. Suchy sygnał nie jest wyrównywany do opóźnienia pętli, więc najlepiej brzmi z pogłosem lub delayem ustawionym na 100% wet.
- Pętla dodaje opóźnienie rzędu 1–2 buforów (przy 256 próbkach i 48 kHz ok. 5–11 ms) plus opóźnienie własne efektów. DAW go nie kompensuje, a pozostałe instrumenty nie są do niego wyrównywane.
- Eksport offline sprawdź na krótkim fragmencie: kolejność liczenia torów zależy od hosta.

## Efekty i modulacja

- Sygnał płynie przez **EXT IN → FX RACK / EXT IN → suma z instrumentami → MASTER FX → MAIN lub RETURN**. Kliknięcie miernika EXT IN otwiera jego rack. Efekty wejścia mają osobny stan w projekcie. Natywny sidechain korzysta z tego samego toru, a aktywny Bridge IN ma przed nim pierwszeństwo.
- **MOD → ENV → EXT FLW** mierzy RMS wejścia przed efektami i przed wyciszeniem SOLO. Możesz np. wysłać perkusję do IN i modulować nią cutoff syntezatora. Włącz SOLO syntezatora, jeśli chcesz słyszeć tylko jego reakcję.
- **AUDIO FLW** reaguje na wspólny miks po efektach wejścia i instrumentów, przed Master FX. Oba detektory wykorzystują poprzedni fragment audio. Ustaw czułość, atak, zwolnienie i wygładzanie w ENV.
- **MIXER → ALL / 1–9 / 10–17** zmienia szerokość i liczbę widocznych kanałów. Numeracja wyjść i ustawienia pozostają bez zmian. EXT IN nie jest osiemnastym syntezatorem.

## Ograniczenia

- Wtyczki muszą pracować w tym samym procesie DAW, z tym samym próbkowaniem i buforami stereo float32. Nie włączaj oddzielnego procesu dla jednej z nich. Numeracja jest wspólna dla projektów uruchomionych w tym samym procesie.
- Kolejność obliczeń zależy od hosta. Kolejki mają po 8192 ramki stereo. Pusty powrót daje ciszę, a przy braku połączenia, zajętym kierunku lub zbyt dużym bloku efekt przepuszcza wejście. W razie przepełnienia powrotu suma trafia na MAIN. Nie ma gwarancji stałej latencji ani automatycznej kompensacji przez DAW.
- Jeśli DAW usypia ciche ścieżki, wyłącz usypianie obu wtyczek. Sprawdź nagrywanie i eksport offline na krótkim fragmencie przed właściwą sesją. STOP ALL zatrzymuje instrumenty, ale nie rozłącza monitoringu zewnętrznego.
- Windows korzysta z lekkiego panelu Win32 i kolorów przekazanych przez otwarty edytor instrumentu. Bez danych motywu są używane kolory domyślne. Na Linuksie Bridge korzysta z parametrów hosta. Standalone nie ładuje wtyczek Bridge.
