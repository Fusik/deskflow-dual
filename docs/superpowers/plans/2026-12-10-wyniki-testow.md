# Wyniki testów - tryb dwukierunkowy

Data: 2026-12-10
Build: Release z gałęzi `dual-control` (paczka `deskflow-dual.zip`), 2 komputery z Windows.
Testował: użytkownik.

| # | Scenariusz | Wynik |
|---|---|---|
| 1 | Mysz A: A -> B -> A; mysz B: B -> A -> B | OK |
| 2 | Kursor A na B, mysz B jedzie na A | OK |
| 3 | Pisanie z obu klawiatur: Shift, Ctrl+C/V, Alt+Tab, polskie znaki | OK |
| 4 | 20 szybkich przejść tam i z powrotem | OK |
| 5 | Restart jednego komputera | OK |
| 6 | Tryb dwukierunkowy wyłączony | nie testowano (nie było w instrukcji dla użytkownika) |

Testy jednostkowe: 33/34 PASS (jedyny błąd: `ArchNetworkTests`, padał już na czystym main - patrz `baseline-failures.txt`).
