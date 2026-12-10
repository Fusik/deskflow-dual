# Dwukierunkowe sterowanie (dwie instancje) - design

Data: 2026-12-10
Status: do akceptacji
Zakres: tylko Windows (oba komputery z Windows; hook wejścia jest specyficzny dla Windows)

## Cel

Klawiatura i mysz **każdego** z dwóch komputerów (A i B) mogą sterować drugim komputerem. Użytkownik siada do dowolnego z nich i jego myszą przejeżdża na drugi ekran, tak jak dziś działa to tylko z serwera.

Poza zakresem: transfer plików (osobny spec), więcej niż 2 komputery w trybie dwukierunkowym, macOS/Linux, zgodność z oficjalnym Deskflow w trybie dwukierunkowym (zwykły tryb serwer/klient działa z oficjalnym bez zmian).

## Założenia

- Każdy komputer uruchamia **dwa procesy** `deskflow-core`:
  - **serwer** (rola jak dziś, nasłuchuje na 24800, w konfiguracji ekranów ma drugi komputer jako sąsiada),
  - **klient** łączący się z serwerem na drugim komputerze.
- Konfliktu portów nie ma: proces klienta nie nasłuchuje, a serwery działają na różnych maszynach.
- `deskflow-core` już pozwala na kilka instancji (`--new-instance`) i własny plik ustawień (`--settings`).

## Problemy do rozwiązania

1. **Ping-pong.** Hook serwera (`src/lib/platform/MSWindowsHook.cpp:486`, `:633`) przetwarza zdarzenia wstrzyknięte, gdy `g_isPrimary`. Ruch, który klient na B wstrzykuje (`SendInput`), widzi serwer na B. Na krawędzi ekranu serwer B wysyła kursor z powrotem na A.
2. **Dwa procesy, jeden kursor.** Gdy serwer A ma kursor "na B", trzyma lokalny kursor A w środku ekranu (warping). Jeśli w tym czasie mysz B przejedzie na A, klient A wstrzykuje ruch, a serwer A dalej go cofa na środek.
3. **Kolizja IPC.** Oba procesy core tworzą lokalny serwer IPC o tej samej nazwie `kCoreIpcName`. `IpcServer::listen()` wywołuje `removeServer`, więc druga instancja zabiera nazwę pierwszej.
4. **GUI obsługuje jeden proces core.** `CoreProcess` uruchamia jeden proces w jednej roli.

## Rozwiązanie

### 1. Znacznik zdarzeń Deskflow (ping-pong)

- Stała `kDeskflowInjectedMarker` (np. `0x44464C57`, "DFLW") w nowym nagłówku `src/lib/platform/MSWindowsInjectMarker.h`.
- Każde `SendInput` w kodzie Deskflow ustawia `dwExtraInfo = kDeskflowInjectedMarker`:
  - `MSWindowsDesks.cpp` - `send_keyboard_input`, `send_mouse_input`,
  - `MSWindowsComputer.cpp` - `fakeLocalKey` oraz ścieżka `fakeMouseMove`/`mouse_event` (jeśli używa `mouse_event`, przejść na `SendInput` albo przekazać znacznik w parametrze `dwExtraInfo`).
- W `keyboardLLHook` i `mouseLLHook`: jeśli `info->dwExtraInfo == kDeskflowInjectedMarker`, zdarzenie przechodzi dalej (`CallNextHookEx`) bez przetwarzania, niezależnie od `g_isPrimary`.
- Zdarzenia wstrzyknięte przez inne programy (AutoHotkey, pulpit zdalny) działają jak dotychczas.
- Filtr jest zawsze włączony, bez opcji. W trybie jednokierunkowym serwer ignoruje wtedy tylko własne sztuczne zdarzenia (np. zwalnianie modyfikatorów przez `fakeLocalKey`) - to pożądane. Warping kursora idzie przez `SetCursorPos`, który nie tworzy zdarzeń w hooku LL, więc filtr go nie dotyczy (potwierdzić w teście ręcznym 1).

### 2. Lokalna koordynacja ról (jeden kursor)

Reguła: **na danym komputerze aktywna może być tylko jedna rola.** Gdy klient na A dostaje kursor od B, serwer na A natychmiast wraca do ekranu lokalnego.

- Nowy kanał lokalny `DualRoleLink` (QLocalServer/QLocalSocket, nazwa `deskflow-dual-<nazwa użytkownika>`):
  - proces **serwera** nasłuchuje,
  - proces **klienta** łączy się (z ponawianiem co 2 s, gdy serwera brak).
- Protokół: jedna linia tekstu na komunikat.
  - klient -> serwer: `ENTER` (wywołane w `Client::enter`).
- Serwer po `ENTER`: jeśli `m_active != m_primaryClient`, wykonuje `jumpToComputer(m_primaryClient)` (istniejąca funkcja używana przez akcję "switch to computer"). To wysyła `COUT` do zdalnego klienta i zdejmuje warping.
- Dlaczego tylko w tę stronę: gdy serwer A wysyła kursor na B, to klient na B dostaje `ENTER` i jego serwer B wraca do lokalnego. Każda maszyna pilnuje się sama, więc drugi kierunek nie jest potrzebny.
- Brak połączenia `DualRoleLink` nie blokuje pracy - procesy działają jak dziś (log ostrzeżenia).

### 3. Nazwa IPC per instancja

- Nowa opcja CLI `--ipc-name <nazwa>` w `CoreArgs`. Domyślnie `kCoreIpcName` (bez zmian dla zwykłego trybu).
- Proces klienta w trybie dwukierunkowym startuje z `--ipc-name <kCoreIpcName>-client`.
- `CoreIpcClient` w GUI dostaje nazwę w konstruktorze.

### 4. GUI

- W ustawieniach serwera nowa sekcja **"Tryb dwukierunkowy"**:
  - checkbox "Steruj też tym komputerem z drugiego (połącz jako klient)",
  - pole "Adres drugiego komputera".
- Gdy włączone i GUI uruchamia serwer, `CoreProcess` uruchamia dodatkowo drugi proces:
  - `deskflow-core client --new-instance --settings <plik>-client.conf --ipc-name ...-client`,
  - plik `-client.conf` GUI generuje z bieżących ustawień (nazwa ekranu, TLS, adres drugiego komputera).
- Status drugiego procesu: jedna dodatkowa linia na pasku stanu ("Klient: połączony z X / rozłączony").
- Start/stop/restart serwera robi to samo z procesem klienta.
- Uruchamianie przez daemon (usługę Windows): w pierwszej wersji tryb dwukierunkowy działa tylko przy starcie procesu z GUI (bez daemona). Opcja daemona do dodania później, jeśli będzie potrzebna.

## Konfiguracja przez użytkownika (oba komputery)

1. Na A i B: GUI w trybie serwera, w układzie ekranów drugi komputer jako sąsiad (A z prawej B, B z lewej A).
2. Na A i B: włączyć "Tryb dwukierunkowy" i wpisać adres drugiego komputera.
3. Za pierwszym razem zaakceptować certyfikat TLS drugiej strony (jak dziś).

## Obsługa błędów

- Drugi proces padnie: GUI restartuje go tak samo jak główny (istniejąca logika ponawiania), status "rozłączony".
- `DualRoleLink` niedostępny: tylko ostrzeżenie w logu; ryzyko szarpania kursora wraca, ale nic się nie blokuje.
- Wiszące modyfikatory (Shift/Ctrl) przy szybkim przełączaniu: istniejąca logika `COUT` zwalnia klawisze; sprawdzić ręcznie w testach.

## Testy

Jednostkowe (`src/unittests`):
- filtr znacznika: zdarzenie z markerem jest pomijane, bez markera przetwarzane (wyciągnąć decyzję do czystej funkcji `shouldIgnoreInjected(flags, extraInfo, isPrimary)`),
- `DualRoleLink`: komunikat `ENTER` wywołuje callback; zerwane połączenie i ponowne łączenie,
- `CoreArgs`: parsowanie `--ipc-name`.

Ręczne (dwa komputery):
1. Mysz A -> B -> A, mysz B -> A -> B: brak odbijania.
2. Kursor A jest na B, chwytam mysz B i jadę na A: kursor przechodzi płynnie, bez szarpania.
3. Pisanie z klawiatury A na B i z klawiatury B na A, z Shift/Ctrl/Alt i polskimi znakami.
4. Szybkie przełączanie tam i z powrotem 20 razy: żadnych wiszących klawiszy.
5. Restart jednego komputera: drugi wraca do pracy po ponownym połączeniu.

## Szacunek

- Znacznik + filtr w hooku + testy: 3-4 godziny.
- `--ipc-name` + `DualRoleLink` + reakcja serwera: 4-6 godzin.
- GUI (opcje, drugi proces, status): 4-6 godzin.
- Testy ręczne i poprawki: 2-4 godziny.
- Razem około 2 dni roboczych, plus jednorazowo 1-2 godziny na środowisko buildu (Qt, vcpkg).
