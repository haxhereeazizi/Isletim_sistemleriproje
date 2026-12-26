# Üretici–Tüketici Sistemi ve Kilitlenme Analizi

C ve POSIX iş parçacıkları ile yazılmış işletim sistemleri dönem projesi.

## Gereksinimler
Linux (veya Windows'ta WSL), `gcc`, `make`.

## Derleme ve çalıştırma
```bash
make                                  # "proje" dosyasını oluşturur
make run                              # configs/ornek.txt ile çalıştırır
make run CONFIG=configs/experiment1.txt
./proje <yapilandirma> [--sessiz] [--kurtarma-yok] [--log DOSYA] [--csv DOSYA]
```

## Deneyler (her biri 60 sn)
```bash
make deney1     # ... deney5
make deneyler   # beşini sırayla çalıştırır, sonuçlar logs/performance.csv
make deney5x    # kilitlenme tespiti doğrulama testi
```

## Yapılandırma biçimi
| Satır | Anlamı |
|---|---|
| `A[22]` | A tamponu, kapasite 22 |
| `t:20` | çalışma süresi (sn) |
| `P1>A` | P1, A'ya üretir |
| `A>C1` | C1, A'dan tüketir |
| `B>C3>A` | C3, B'den tüketir, A'ya üretir |
| `P1:2` | P1'in aralığı (ms) |
| `P1!A,B` | yapay kilitlenme: önce A, sonra B kilidi |

`//` veya `#` sonrası yorumdur.

## Dizin yapısı
- `src/` kaynak kodlar
- `configs/` yapılandırma dosyaları
- `logs/` terminal çıktıları ve sonuçlar
- `tests/` tespit modülü test sürücüsü
- `docs/REPORT.pdf` teknik rapor
