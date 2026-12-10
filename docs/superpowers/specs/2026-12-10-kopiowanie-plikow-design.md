# Kopiowanie plików przez schowek - design

Data: 2026-12-10
Status: zaakceptowany w rozmowie (3 sekcje), do przeglądu jako dokument
Zakres: Windows <-> Windows, bezpośrednio między serwerem a klientem
Gałąź: `file-copy` (od `master` z trybem dwukierunkowym)

## Cel

Ctrl+C na plikach lub folderach w Eksploratorze na jednym komputerze, przejście kursorem na drugi, Ctrl+V w Eksploratorze wkleja te pliki. Do 100 MB na jedno kopiowanie, w obu kierunkach (serwer -> klient i klient -> serwer).

## Poza zakresem

- Przekazywanie klient -> klient przez serwer (3+ komputery).
- macOS / Linux (konwerter `CF_HDROP` tylko dla Windows; reszta kodu jest przenośna).
- Pobieranie dopiero przy Ctrl+V (wirtualne pliki, opóźnione renderowanie).
- Ustawianie limitu w GUI (limit jest stałą).
- Przeciągnij-upuść między ekranami.

## Decyzje

| Decyzja | Wybór | Dlaczego |
|---|---|---|
| Wklejanie | Ctrl+V w Eksploratorze po pobraniu w tle | naturalne, bez zmiany nawyków |
| Foldery | tak, rekurencyjnie | zaznaczanie folderów jest częste |
| Kanał danych | istniejące połączenie Deskflow (TLS) | oba kierunki, brak nowego portu i zmian w zaporze |
| Model | pull: manifest w schowku, zawartość na żądanie | schowek wysyłany jest przy każdym przejściu kursora; 100 MB nie może w nim siedzieć |
| Wersja protokołu | bez zmian (1.8) | oficjalny Deskflow pomija nieznane formaty schowka (`IClipboard::unmarshall`, `format < TotalFormats`), a nowe komunikaty wysyła tylko strona, która dostała manifest, czyli tylko nasza wersja |

## Przepływ

1. **Ctrl+C na A.** `MSWindowsClipboardFilesConverter` czyta `CF_HDROP` i zwraca format `IClipboard::Format::Files` = lista lokalnych ścieżek (UTF-8, jedna na linię).
2. **Oferta (A).** Przy wysyłaniu schowka (`Server::onClipboardChanged` dla ekranu głównego, `Client::sendClipboard`) most `FileClipboardBridge::toWire` zamienia listę ścieżek na ofertę w `FileOfferRegistry` i podmienia w schowku dane formatu `Files` na **manifest**.
3. **Manifest (B).** B dostaje schowek. Przy odbiorze (`Client::setClipboard`; po stronie serwera przy wejściu kursora na ekran główny) `FileClipboardBridge::fromWire` wyjmuje manifest z danych schowka, ustawia resztę formatów (tekst itd.) normalnie, a dla manifestu:
   - `tooLarge` -> powiadomienie, koniec,
   - inaczej -> `FileReceiver` startuje i wysyła `DFRQ <id>`.
4. **Przesył (A -> B).** `FileSender` dla oferty `<id>` wysyła sekwencję `DFCH`. Kolejny kawałek idzie dopiero po `EventTypes::StreamOutputFlushed` na strumieniu połączenia, więc w buforze wyjściowym jest najwyżej 64 KB danych plików przed zdarzeniami wejścia.
5. **Gotowe (B).** Pliki są w `%TEMP%\Deskflow\incoming\<id>\`. B ustawia lokalny schowek: format `Files` z listą ścieżek elementów najwyższego poziomu (konwerter tworzy `CF_HDROP`) oraz znacznik "Deskflow Ownership". Powiadomienie "Pliki gotowe - Ctrl+V".

## Komponenty

Wszystko poza konwerterem w bibliotece `app` (`src/lib/deskflow/filetransfer/`), bez zależności od Windows.

| Moduł | Odpowiedzialność | Interfejs (szkic) |
|---|---|---|
| `FileManifest` | struktura + serializacja | `struct FileEntry { std::string relPath; uint64_t size; bool isDir; }`; `struct FileManifest { std::string id; uint64_t totalSize; bool tooLarge; std::vector<FileEntry> entries; }`; `std::string serialize(const FileManifest&)`; `std::optional<FileManifest> parse(std::string_view)` |
| `FileOfferRegistry` | oferty po stronie nadawcy | `FileManifest createOffer(const std::vector<std::string>& localPaths)`; `const Offer* find(const std::string& id) const`; trzyma ostatnie 4 oferty |
| `FileSender` | strumieniowanie oferty | konstruktor (oferta, funkcja wysyłająca kawałek); `void sendNext()` wołane po starcie i po każdym `StreamOutputFlushed`; `bool done() const` |
| `FileReceiver` | zapis i walidacja | `void onChunk(uint8_t type, std::string_view payload)`; wynik: `Completed{topLevelPaths}` / `Failed{reason}`; `void abort()`; timeout 15 s |
| `FileClipboardBridge` | schowek <-> łącze | `toWire(IClipboard&, FileOfferRegistry&)`; `fromWire(...) -> std::optional<FileManifest>` |
| `MSWindowsClipboardFilesConverter` (`src/lib/platform`) | `CF_HDROP` <-> lista ścieżek | implementuje `IMSWindowsClipboardConverter` |

Nowy format: `IClipboard::Format::Files` przed `TotalFormats`. Na łączu dane tego formatu to zawsze manifest, lokalnie (platforma) to zawsze lista ścieżek. Zamianę robi wyłącznie `FileClipboardBridge`.

## Format manifestu

Tekst UTF-8, linie rozdzielone `\n`:

```
DFMANIFEST 1
id <32 znaki hex>
total <bajty>
toolarge <0|1>
d <ścieżka względna>
f <rozmiar> <ścieżka względna>
...
```

Ścieżki względne z separatorem `/`. Kolejność: folder przed swoją zawartością.

## Komunikaty

| Kod | Format | Kierunek | Znaczenie |
|---|---|---|---|
| `DFRQ` | `DFRQ%s` | odbiorca -> nadawca | żądanie oferty o id |
| `DFCH` | `DFCH%1i%s` | nadawca -> odbiorca | kawałek: `1` początek pliku (`<rozmiar> <ścieżka>`), `2` dane (do 64 KB), `3` koniec oferty, `4` błąd (tekst) |

Foldery: odbiorca tworzy je z manifestu przed pierwszym plikiem. Obsługa: `ClientProxy1_8::parseMessage` (serwer odbiera od klienta) i `ServerProxy::parseMessage` (klient odbiera od serwera). Nieznane id w `DFRQ` -> `DFCH` typ `4` "unknown offer".

## Limity

- 100 MB (104 857 600 B) sumy plików na ofertę: `kMaxFileTransferBytes`.
- 10 000 wpisów na ofertę: `kMaxFileTransferEntries`.
- Przekroczenie: manifest z `toolarge 1`, bez wpisów, z sumą policzoną do momentu przekroczenia.
- 64 KB na kawałek danych: `kFileChunkBytes`.

## Obsługa błędów

| Sytuacja | Zachowanie |
|---|---|
| Plik zniknął/zablokowany na A | `DFCH 4 "cannot read <ścieżka>"`; B przerywa, kasuje folder transferu, powiadomienie z nazwą |
| Rozłączenie | B przerywa i kasuje folder transferu |
| Brak kawałka przez 15 s | B przerywa (timeout) |
| Nowy manifest w trakcie pobierania | B porzuca stare (abort + kasowanie), zaczyna nowe |
| Ścieżka z `..`, bezwzględna, z dyskiem, pusta | B odrzuca cały transfer, `LOG_WARN` |
| Więcej bajtów niż w nagłówku pliku / plik spoza manifestu / suma > limit | B przerywa |
| Brak miejsca na dysku / błąd zapisu | B przerywa, powiadomienie |

## Sprzątanie

Przed każdym nowym pobraniem B kasuje podfoldery `%TEMP%\Deskflow\incoming\` starsze niż 24 h. Bieżący i nowsze zostają (Eksplorator może z nich wklejać).

## Ochrona przed echem

Decyduje reguła ścieżek: `FileClipboardBridge::toWire` nie tworzy oferty, gdy wszystkie ścieżki leżą w `%TEMP%\Deskflow\incoming\` - wtedy format `Files` jest pomijany w wysyłanym schowku (pozostałe formaty idą normalnie).

Znacznik "Deskflow Ownership" (`MSWindowsClipboard::isOwnedByDeskflow`) Deskflow ustawia jak dziś przy każdym zapisie schowka; nie polegamy na nim w tej funkcji, bo działa per proces, a w trybie dwukierunkowym na jednym komputerze są dwa procesy core.

## Powiadomienia

Core -> GUI istniejącym `ipcSendToClient("fileTransfer", "<stan>|<pliki>|<bajty>|<tekst>")`, stany: `started`, `done`, `tooLarge`, `failed`. GUI (`CoreProcess::onCoreIpcMessageReceived` -> sygnał -> `MainWindow`) pokazuje `QSystemTrayIcon::showMessage`:
- "Pobieranie 3 plików (45 MB)...",
- "Pliki gotowe - Ctrl+V",
- "Za dużo: 230 MB (limit 100 MB)",
- "Kopiowanie plików nie powiodło się: <powód>".

W trybie dwukierunkowym oba procesy core wysyłają to do GUI swoimi kanałami IPC; GUI pokazuje powiadomienia z obu.

## Testy

Jednostkowe (bez sieci):
- `FileManifest`: serializacja w obie strony, odrzucenie złego nagłówka, złych rozmiarów, pustych ścieżek.
- `FileOfferRegistry`: rekurencja (folder z podfolderami), suma, `tooLarge` przy > 100 MB (rzadki plik bez zapisu danych), limit wpisów, nieistniejąca ścieżka.
- `FileReceiver`: odrzucenie `..` i ścieżek bezwzględnych, nadmiar bajtów, timeout, abort kasuje folder.
- Pętla `FileSender` -> `FileReceiver` w pamięci: pliki odtworzone bajt w bajt, kawałki <= 64 KB, `sendNext` wysyła jeden kawałek na wywołanie.
- `FileClipboardBridge`: ścieżki -> manifest na łączu; ścieżki z `incoming` -> brak formatu `Files`.
- `MSWindowsClipboardFilesConverter`: lista ścieżek -> `CF_HDROP` -> ta sama lista.

Ręczne (dwa komputery):
1. Plik 1 KB A -> B, Ctrl+V w Eksploratorze.
2. Folder z podfolderami ~50 MB B -> A.
3. Plik 150 MB: powiadomienie "za dużo", nic się nie pobiera.
4. Ruch myszą w trakcie przesyłu 100 MB: brak odczuwalnych przycięć kursora.
5. Rozłączenie w trakcie: brak pozostałości w `incoming`.
6. Zwykły tekst w schowku działa jak przedtem.
7. Po wklejeniu na B przejście kursorem na A nie pobiera tych samych plików z powrotem.

## Szacunek

3-4 dni robocze, w tym około pół dnia testów ręcznych i poprawek.
