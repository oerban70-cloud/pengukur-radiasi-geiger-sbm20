# Pengukur Radiasi dengan Tabung Geiger SBM-20 + OLED SSD1306 + ESP32

Rumahmu aman dari radiasi? Alat kecil ini menghitung partikel radiasi
dengan tabung Geiger SBM-20, lalu menampilkan laju dosisnya di layar
OLED: angka mikrosievert per jam (µSv/h) dan hitungan CPM (counts per
minute). Buzzer berdetik pelan tiap partikel masuk, dan berbunyi keras
sebagai alarm bila laju dosis melewati ambang 0,5 µSv/h.

Video penjelasan (60 detik):
https://youtube.com/shorts/zAZpBP1RC9k

## Kejujuran soal batasan

Ini adalah alat BELAJAR buatan sendiri (DIY), BUKAN alat ukur resmi
dan BUKAN pengganti dosimeter yang terkalibrasi. Faktor konversi
0,0057 µSv/h per CPM di sketch ini berasal dari lembar data SBM-20,
tapi tabung bekas atau modul counter yang berbeda bisa memberi angka
yang menyimpang. Jangan pakai alat ini untuk keputusan keselamatan
radiasi yang serius.

PERINGATAN TEGANGAN TINGGI: modul counter menaikkan tegangan tabung
SBM-20 sampai sekitar 400 V DC. Jangan menyentuh kaki tabung atau
jalur tegangan tinggi saat alat menyala. Rakit dan periksa kabel
dalam keadaan adaptor TERCABUT.

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat |
| Modul Geiger SBM-20 | Tabung Geiger SBM-20 + rangkaian tegangan tinggi ~400 V, output pulsa digital |
| OLED SSD1306 128x64 I2C (0x3C) | Menampilkan laju dosis µSv/h, CPM, total pulsa, dan status |
| Buzzer pasif | Klik tiap pulsa + alarm saat laju dosis di atas ambang |
| Adaptor USB 5V 2A | Catu daya |

## Wiring

| Dari | Ke |
|---|---|
| Modul Geiger OUT | GPIO27 (interupsi FALLING, pull-up internal) |
| Modul Geiger VCC | 5V (dari adaptor) |
| Modul Geiger GND | GND |
| OLED SDA | GPIO21 |
| OLED SCL | GPIO22 |
| OLED VCC | 5V (dari adaptor) |
| OLED GND | GND |
| Buzzer + | GPIO25 |
| Buzzer - | GND |
| Adaptor 5V | VIN ESP32 |
| Adaptor GND | GND |

OLED SSD1306 memakai bus I2C bawaan ESP32 (SDA GPIO21, SCL GPIO22).
Alamat I2C modul yang umum adalah 0x3C; bila layar gelap, coba 0x3D.

## Cara kerja

1. Saat dinyalakan, alat memasang interupsi di GPIO27. Setiap
   partikel radiasi yang ditangkap tabung SBM-20 membuat modul
   counter mengirim satu pulsa LOW singkat, dan interupsi menambah
   penghitung total pulsa (`totalPulsa`).
2. Tiap 1 detik, alat menghitung berapa pulsa yang masuk selama
   detik itu dan menyimpannya ke jendela geser 60 detik
   (`pulsaPerDetik`). CPM adalah jumlah seluruh isi jendela —
   jadi angkanya stabil, tapi tetap mengikuti perubahan.
3. CPM diubah menjadi laju dosis dengan faktor konversi SBM-20
   dari lembar data: 1 CPM = 0,0057 µSv/h
   (`FAKTOR_KONVERSI_USV_PER_CPM`). Turunannya: sensitivitas
   tabung 29 pulsa/detik per mR/jam; 1 mR/jam = 10 µSv/jam, jadi
   2,9 pulsa/detik per µSv/jam = 174 CPM per µSv/jam, alias
   0,0057 µSv/jam per CPM.
4. Layar menampilkan laju dosis besar di tengah, CPM dan total
   pulsa di bawahnya, plus status: "AMAN - latar normal" bila di
   bawah ambang, "WASPADA!" bila sama dengan atau di atas
   0,5 µSv/h (`AMBANG_ALARM_USV_PER_JAM`). Buzzer berdetik
   singkat (3000 Hz, 5 ms) tiap pulsa, dan berbunyi alarm
   (1000 Hz, 200 ms) tiap detik selama status waspada.
5. Setiap pembacaan juga dicetak ke Serial, contohnya:

```
CPM: 23 | Dosis: 0.131 uSv/jam | Total pulsa: 412 | Status: AMAN
CPM: 96 | Dosis: 0.547 uSv/jam | Total pulsa: 1893 | Status: WASPADA
```

Latar radiasi normal di dalam rumah sekitar 0,1-0,3 µSv/jam
(kira-kira 18-53 CPM dengan tabung ini). Ambang alarm 0,5 µSv/jam
di sketch hanyalah contoh awal — sesuaikan dengan latar di
tempatmu setelah alat berjalan beberapa menit.

## Konfigurasi

Semua pengaturan ada di bagian atas sketch
`PengukurRadiasiGeigerSbm20/PengukurRadiasiGeigerSbm20.ino`:

| Konstanta | Nilai | Keterangan |
|---|---|---|
| `PIN_GEIGER_PULSA` | GPIO27 | Output pulsa modul Geiger (interupsi FALLING) |
| `ALAMAT_OLED` | 0x3C | Alamat I2C OLED SSD1306 |
| `PIN_SDA_OLED` / `PIN_SCL_OLED` | GPIO21 / GPIO22 | Bus I2C OLED |
| `PIN_BUZZER` | GPIO25 | Buzzer pasif |
| `FAKTOR_KONVERSI_USV_PER_CPM` | 0,0057 | Faktor SBM-20 dari lembar data |
| `AMBANG_ALARM_USV_PER_JAM` | 0,5 | Ambang alarm (µSv/h) |
| `JENDELA_CPM_DETIK` | 60 | Jendela geser hitung CPM (detik) |
| `INTERVAL_TAMPIL_MS` | 1000 | Jeda antar pembaruan layar |
| `FREKUENSI_KLIK_HZ` / `DURASI_KLIK_MS` | 3000 Hz / 5 ms | Klik tiap pulsa |
| `FREKUENSI_ALARM_HZ` / `DURASI_ALARM_MS` | 1000 Hz / 200 ms | Nada alarm |

## Hasil compile (terverifikasi)

- Board: ESP32 Dev Module (ESP32 core 4.0.0)
- Arduino CLI 1.6.0, compile 1 Des 2026
- Sketch: 340.219 byte (25% dari 1.310.720 byte)
- RAM (global): 25.604 byte (7% dari 327.680 byte)
- Library: Adafruit SSD1306 2.5.18, Adafruit GFX Library 2.0.0,
  Adafruit BusIO 1.17.4 (tersedia di folder `libraries/`)

## Skema

![Skema](schematic.png)

## Lisensi

MIT — lihat file `LICENSE`.
