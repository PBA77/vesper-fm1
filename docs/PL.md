# Vesper 1.1 na M-VAVE FM-1

Vesper to dwuwarstwowy syntezator parafoniczny z 32 presetami, rezonatorami, granulacją i efektami stereo. Każdy z dwóch rdzeni FM-1 liczy osobną warstwę.

**[Pobierz instalator z ROM-em](https://github.com/PBA77/vesper-fm1/releases/download/v1.1/vesper-fm1-installer.zip)** · [Sam ROM](https://github.com/PBA77/vesper-fm1/releases/download/v1.1/vesper-1.1.fwsc)

[▶ Posłuchaj Vespera](https://pba77.github.io/vesper-fm1/) · Pięć nagrań z modułu, dwie aranżacje z Logic Pro i pięć pojedynczych brzmień.

## Wgrywanie

1. Aktualizacja zastępuje obecny firmware. Aby zachować możliwość przywrócenia także zapisanych danych, wykonaj pełną kopię swojego FM-1. [M-Flasher](https://github.com/jvitkauskas/m-flasher)
2. Rozpakuj cały ZIP, podłącz włączony moduł kablem USB do transmisji danych i zamknij aplikacje korzystające z MIDI. Na komputerze potrzebny jest Python 3.11 lub 3.12 oraz dostęp do internetu przy pierwszym uruchomieniu instalatora.
3. W Windows uruchom `Install.cmd`. W macOS lub Linuksie otwórz terminal w rozpakowanym folderze i wpisz `sh Install.command`.
4. Sprawdź urządzenie pokazane przez instalator. Wpisz **y** i poczekaj na restart oraz potwierdzenie **FM-1_841**. Podczas zapisu zostaw kabel podłączony. Jeśli Vesper nie startuje, przytrzymaj **OCT−** przy włączaniu i ponów instalację. [Szczegóły i odzyskiwanie](INSTALL.md)

## Gra i pokrętła

**PRESETS** wybiera jedną z 32 barw z banku w module. Po pięciu pierwszych barwach znajdziesz pady, niskie drony, uderzenia i dzwonki, pulsujące tekstury oraz szumy i pejzaże. Barwa A przywołuje zapisany efekt wyjściowy, jeśli ma go w presecie. Wybór B zachowuje wspólny efekt. **MASTER** ustawia głośność wyjścia fizycznego. Sygnał USB do nagrywania jest pobierany przed MASTER. **OCT− / OCT+** przesuwają klawiaturę. Cztery pokrętła odpowiadają polom ekranu od lewej do prawej i od góry do dołu. Stronę zmieniasz właściwym przyciskiem albo pokrętłem **ALGORITHM**.

| Strona | 1 | 2 | 3 | 4 |
| --- | --- | --- | --- | --- |
| ARP (LAYERS) | preset A | preset B | miks 0–127, od A do B | wybór warstwy do edycji |
| HOME | FM, głębokość modulacji fazy | CLOUD, poziom granów | RING, sprzężenie rezonatorów | DRIFT, głębokość i tempo powolnej modulacji |
| FX | TUNE, strój rezonatorów, 64 śledzi nutę bez transpozycji | DAMP, tłumienie góry w sprzężeniu | SPACE, szerokość stereo i ślad chmury | WET, poziom efektów |
| ENV | ATTACK, narastanie wspólnej obwiedni | RELEASE, wybrzmiewanie po puszczeniu ostatniej nuty | TONE, jasność warstwy tonalnej | EXCITE, przejście od tonu do tarcia i impulsów |
| SEQ | BPM | GATE %, długość nuty | NOTE, wysokość kroku | MOTION, akcent i zmiana barwy |

Naciśnij **ARP**, żeby wejść na ekran **LAYERS**. Czwarta gałka wybiera warstwę dla **PRESETS**, **HOME**, **FX** i **ENV**. Litera obok nazwy barwy pokazuje edytowaną warstwę. Po uruchomieniu miks jest ustawiony na A.

Przytrzymaj akord w **Night Mycelium** i podkręć **EXCITE** na **ENV**. W **Copper Rain** zagraj krótkimi nutami lub wciśnij **PLAY**. Porusz **TUNE** na **FX** w przerwie między nutami i posłuchaj ogona.

## Efekty na sumie

Naciśnij **GLO** i obróć **SELECT** albo wciskaj **SEL**. Na ekranie **OUTPUT FX** wybierasz jeden efekt na cały tor stereo, za rezonatorami i granulatorem. Po włączeniu urządzenia wybrany jest **BYPASS**.

| Efekt | 1 | 2 | 3 | 4 |
| --- | --- | --- | --- | --- |
| TAPE | MIX | SPEED 0,50×–2,00× | REGEN, sprzężenie | WEAR, falowanie wysokości i kolor taśmy |
| DARK HALL | MIX | TIME, czas wybrzmiewania | DAMP, tłumienie góry | DRIFT, płynna modulacja pogłosu |
| SHATTER | MIX | GRID, podział opóźnienia w tempie sekwencera | REGEN, sprzężenie | CHOP, głębokość rytmicznego cięcia |

W **TAPE** przytrzymaj dźwięk, puść go i obróć drugą gałkę, kiedy trwają powtórki. Ruch prędkości zmienia ich wysokość. **REGEN** wydłuża pętlę, a **WEAR** dodaje wolne falowanie, szybkie drżenie i zmiękcza górę.

## Filtry na sumie A/B

Z ekranu HOME naciśnij **GLO** dwa razy, aby wejść na **FILTER**. Pokrętło **ALGORITHM** także daje dostęp do tej strony. Ustawienia działają wspólnie dla obu warstw i pozostają aktywne przy zmianie presetów.

| Gałka | MIDI | Działanie |
| --- | --- | --- |
| LOW CUT | CC 35 | Odcina dół na wyjściu, także w ogonach efektów. Dwa bieguny po 25–220 Hz, 12 dB/okt. Wartość 0 wyłącza filtr. |
| CUTOFF | CC 36 | Częstotliwość filtra dolnoprzepustowego przed efektami. Zakres ok. 75 Hz–6,4 kHz. Wartość 127 omija filtr i jego przester. |
| RESO | CC 37 | Podbicie przy częstotliwości CUTOFF. Górna część zakresu daje wąski, śpiewający rezonans. |
| DRIVE | CC 38 | Płynne nasycenie na wejściu filtra dolnoprzepustowego z nadpróbkowaniem 4×. Przy wartości 0 wejście pozostaje czyste. |

Po restarcie LOW CUT ma wartość 0, CUTOFF 127, a RESO i DRIVE 0. Na początek do basu ustaw LOW CUT na 65. W pętli acidowej ustaw RESO na 100, DRIVE na 90 i obracaj CUTOFF między 35 a 90.

## Sekwencer

**PLAY** uruchamia lub zatrzymuje ośmiokrokową pętlę ósemek. Możesz grać na klawiaturze równocześnie. Pętla korzysta z jednego z czterech głosów, kiedy jest dostępny. Każdy krok ma własne MOTION, które zmienia głębokość FM, jasność filtra, grany akcent i odpowiedź efektu. Również pauza może zmienić barwę wybrzmiewającego dźwięku.

W widoku **SEQ** wybierz krok pokrętłem **SELECT** lub przyciskiem **SEL**. **REC** włącza wpisywanie klawiszami od wybranego kroku. Po każdej nucie kursor przesuwa się dalej. **EDIT** wstawia pauzę. Przy włączonym REC również po pauzie kursor przesuwa się dalej. Barwa i pattern edytowane są w RAM. Po ponownym włączeniu wracają wartości fabryczne.

USB i TRS przyjmują nuty na kanale MIDI 1. CC 16–27 zmieniają parametry warstwy A, a CC 40–51 te same parametry warstwy B. Program Change 0–31 wybiera preset A, CC 33 o wartości 0–31 wybiera preset B, CC 34 ustawia miks A/B, a MIDI Start i Stop sterują transportem z wewnętrznym tempem FM‑1.

CC 28 wybiera efekt na sumie wartościami 0–3 w kolejności BYPASS, TAPE, DARK HALL, SHATTER. CC 29–32 zmieniają jego cztery parametry.


[Budowanie ROM-u i Vesper TI dla Logic Pro](BUILD.md) · [Kod i licencje](../LICENSING.md)
