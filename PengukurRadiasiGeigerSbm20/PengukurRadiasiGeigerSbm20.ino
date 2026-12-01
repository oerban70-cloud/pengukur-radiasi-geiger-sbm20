// ============================================================
//  Pengukur Radiasi dengan Tabung Geiger SBM-20 + OLED SSD1306
//  + Buzzer + ESP32
// ------------------------------------------------------------
//  Tabung Geiger SBM-20 mendeteksi partikel radiasi pengion
//  (sinar gamma / beta). Setiap partikel yang masuk membuat
//  tabung "meletup" dan modul counter mengirim satu pulsa
//  digital ke ESP32. ESP32 menghitung pulsa lewat interupsi,
//  mengubahnya menjadi CPM (counts per minute), lalu
//  mengonversinya menjadi laju dosis dalam mikrosievert per
//  jam (µSv/h) dan menampilkannya di layar OLED. Buzzer
//  berdetik pelan tiap pulsa, dan berbunyi keras sebagai alarm
//  bila laju dosis melewati ambang.
//
//  PERINGATAN TEGANGAN TINGGI: modul counter menaikkan
//  tegangan tabung SBM-20 sampai sekitar 400 V DC. JANGAN
//  menyentuh kaki tabung atau jalur tegangan tinggi saat alat
//  menyala. Rakit dan periksa kabel dalam keadaan adaptor
//  TERCABUT.
//
//  PERINGATAN JUJUR: ini alat BELAJAR buatan sendiri (DIY),
//  BUKAN alat ukur resmi dan BUKAN pengganti dosimeter yang
//  terkalibrasi. Angka konversi di bawah memakai faktor
//  SBM-20 dari lembar datanya, tapi tabung bekas / modul yang
//  berbeda bisa memberi angka yang menyimpang. Jangan pakai
//  alat ini untuk keputusan keselamatan radiasi yang serius.
//
//  Library yang dibutuhkan (Arduino Library Manager):
//    - Adafruit SSD1306 by Adafruit
//    - Adafruit GFX Library by Adafruit
//    - Adafruit BusIO by Adafruit
//    (Wire bawaan ESP32 core, tidak perlu instal)
// ============================================================

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Wire.h>

// ---------------- KONFIGURASI ----------------

// Modul counter Geiger: output pulsa digital -> GPIO27.
// Modul mengirim pulsa LOW singkat tiap partikel terdeteksi,
// jadi interupsi dipasang pada sisi TURUN (FALLING) dengan
// pull-up internal ESP32.
const uint8_t PIN_GEIGER_PULSA = 27;

// OLED SSD1306 128x64: bus I2C, SDA -> GPIO21, SCL -> GPIO22
// (pin I2C bawaan ESP32). Alamat I2C modul yang umum 0x3C;
// bila layar gelap, coba 0x3D dengan pemindai I2C.
const uint8_t ALAMAT_OLED = 0x3C;
const uint8_t LEBAR_OLED = 128;
const uint8_t TINGGI_OLED = 64;
const uint8_t PIN_SDA_OLED = 21;
const uint8_t PIN_SCL_OLED = 22;

// Buzzer pasif: satu kaki -> GPIO25, kaki lain -> GND.
// Buzzer pasif butuh sinyal nada dari ESP32 (tone), bukan
// sekadar HIGH seperti buzzer aktif.
const uint8_t PIN_BUZZER = 25;

// Kecepatan Serial untuk log pembacaan.
const unsigned long KECEPATAN_SERIAL = 115200;

// Faktor konversi SBM-20 (lembar data): tabung ini memberi
// sekitar 175 pulsa per menit untuk laju dosis 1 µSv/h,
// jadi 1 CPM = 1 / 175 = 0,0057 µSv/h.
// (Turunan: sensitivitas 29 pulsa/detik per mR/jam;
//  1 mR/jam = 10 µSv/h, jadi 2,9 pulsa/detik per µSv/h
//  = 174 CPM per µSv/h -> 0,0057 µSv/h per CPM.)
const float FAKTOR_KONVERSI_USV_PER_CPM = 0.0057f;

// Ambang alarm (µSv/h): latar radiasi normal di dalam rumah
// sekitar 0,1-0,3 µSv/h. Di atas 0,5 µSv/h alat berbunyi
// dan layar menampilkan "WASPADA!".
const float AMBANG_ALARM_USV_PER_JAM = 0.5f;

// Jendela hitung CPM (detik): CPM dihitung dari pulsa yang
// masuk dalam 60 detik terakhir (jendela geser per detik),
// supaya angka stabil tapi tetap mengikuti perubahan.
const uint8_t JENDELA_CPM_DETIK = 60;

// Jeda antar pembaruan layar (milidetik): layar diperbarui
// tiap 1 detik, seiring pergeseran jendela CPM.
const unsigned long INTERVAL_TAMPIL_MS = 1000;

// Nada klik tiap pulsa: 3000 Hz selama 5 ms (sangat singkat,
// seperti detak Geiger counter asli).
const uint16_t FREKUENSI_KLIK_HZ = 3000;
const uint16_t DURASI_KLIK_MS = 5;

// Nada alarm: 1000 Hz selama 200 ms, dibunyikan tiap detik
// selama laju dosis di atas ambang.
const uint16_t FREKUENSI_ALARM_HZ = 1000;
const uint16_t DURASI_ALARM_MS = 200;

// ---------------- OBJEK ----------------

Adafruit_SSD1306 oled(LEBAR_OLED, TINGGI_OLED, &Wire, -1);

// ---------------- VARIABEL ----------------

// Dihitung oleh ISR (interupsi): total pulsa sejak nyala.
volatile unsigned long totalPulsa = 0;

// Jendela geser: jumlah pulsa tiap detik dalam 60 detik
// terakhir (indeks = detik ke berapa dalam jendela).
uint16_t pulsaPerDetik[JENDELA_CPM_DETIK] = {0};
uint8_t indeksDetik = 0;
unsigned long pulsaPadaDetikLalu = 0;

// Waktu pembaruan layar terakhir.
unsigned long waktuTampilTerakhir = 0;

// Hasil hitung terakhir (untuk layar + log).
uint16_t cpmTerakhir = 0;
float dosisTerakhir = 0.0f;
bool statusWaspadaTerakhir = false;

// ---------------- FUNGSI ----------------

// ISR interupsi pulsa Geiger: dipanggil tiap sisi turun di
// GPIO27. Hanya menambah penghitung — JANGAN ada Serial,
// delay, atau tone di dalam ISR.
void IRAM_ATTR tanganiPulsaGeiger() {
  totalPulsa++;
}

// Menghitung CPM dari jendela 60 detik terakhir: jumlahkan
// seluruh isi pulsaPerDetik.
uint16_t hitungCpm() {
  unsigned long jumlah = 0;
  for (uint8_t i = 0; i < JENDELA_CPM_DETIK; i++) {
    jumlah += pulsaPerDetik[i];
  }
  return (uint16_t)jumlah;
}

// Mengubah CPM menjadi laju dosis µSv/h dengan faktor
// konversi SBM-20 dari lembar data.
float hitungDosisUsvPerJam(uint16_t cpm) {
  return cpm * FAKTOR_KONVERSI_USV_PER_CPM;
}

// Menentukan status waspada: true bila laju dosis sama
// dengan atau di atas ambang alarm.
bool tentukanWaspada(float dosisUsvPerJam) {
  return dosisUsvPerJam >= AMBANG_ALARM_USV_PER_JAM;
}

// Menampilkan hasil di OLED: laju dosis besar di tengah,
// CPM + total pulsa di bawahnya, status di baris bawah.
void tampilkanHasil(uint16_t cpm, float dosisUsvPerJam, bool waspada) {
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 0);
  oled.println("RADIASI (uSv/jam)");
  oled.setTextSize(3);
  oled.setCursor(0, 14);
  oled.print(dosisUsvPerJam, 2);
  oled.setTextSize(1);
  oled.setCursor(0, 42);
  oled.print("CPM: ");
  oled.print(cpm);
  oled.print("  Total: ");
  oled.print(totalPulsa);
  oled.setCursor(0, 54);
  if (waspada) {
    oled.print("WASPADA! Di atas ambang");
  } else {
    oled.print("AMAN - latar normal");
  }
  oled.display();
}

// Bunyi klik sangat singkat tiap pulsa terdeteksi
// (seperti detak Geiger counter asli).
void bunyikanKlik() {
  tone(PIN_BUZZER, FREKUENSI_KLIK_HZ, DURASI_KLIK_MS);
}

// Bunyi alarm saat laju dosis di atas ambang.
void bunyikanAlarm() {
  tone(PIN_BUZZER, FREKUENSI_ALARM_HZ, DURASI_ALARM_MS);
}

// Mencetak satu baris log ke Serial: CPM, laju dosis,
// total pulsa, dan status.
void cetakLog(uint16_t cpm, float dosisUsvPerJam, bool waspada) {
  Serial.print("CPM: ");
  Serial.print(cpm);
  Serial.print(" | Dosis: ");
  Serial.print(dosisUsvPerJam, 3);
  Serial.print(" uSv/jam | Total pulsa: ");
  Serial.print(totalPulsa);
  Serial.print(" | Status: ");
  Serial.println(waspada ? "WASPADA" : "AMAN");
}

// ---------------- SETUP & LOOP ----------------

void setup() {
  Serial.begin(KECEPATAN_SERIAL);
  pinMode(PIN_GEIGER_PULSA, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);

  // Interupsi pulsa Geiger di sisi turun (modul mengirim
  // pulsa LOW singkat tiap partikel terdeteksi).
  attachInterrupt(digitalPinToInterrupt(PIN_GEIGER_PULSA),
                  tanganiPulsaGeiger, FALLING);

  // Bus I2C untuk OLED (SDA GPIO21, SCL GPIO22).
  Wire.begin(PIN_SDA_OLED, PIN_SCL_OLED);

  // Nyalakan OLED; bila gagal, beri tahu lewat Serial dan
  // tetap jalan (log Serial masih menampilkan hasil).
  if (!oled.begin(SSD1306_SWITCHCAPVCC, ALAMAT_OLED)) {
    Serial.println("OLED tidak ditemukan di 0x3C! Cek kabel SDA/SCL.");
  } else {
    oled.clearDisplay();
    oled.display();
  }

  Serial.println("Pengukur radiasi — SBM-20 + OLED + ESP32");
  Serial.println("Latar normal 0,1-0,3 uSv/jam. Ambang alarm 0,5 uSv/jam.");
  Serial.println("HATI-HATI: modul tabung memakai tegangan tinggi ~400 V.");
}

void loop() {
  unsigned long sekarang = millis();

  // Tiap 1 detik: geser jendela CPM, hitung CPM + dosis,
  // perbarui layar, cetak log, bunyikan alarm bila waspada.
  if (sekarang - waktuTampilTerakhir >= INTERVAL_TAMPIL_MS) {
    waktuTampilTerakhir = sekarang;

    // Pulsa yang masuk selama 1 detik terakhir.
    unsigned long totalSekarang = totalPulsa;
    uint16_t pulsaDetikIni =
        (uint16_t)(totalSekarang - pulsaPadaDetikLalu);
    pulsaPadaDetikLalu = totalSekarang;

    // Simpan ke jendela geser 60 detik.
    pulsaPerDetik[indeksDetik] = pulsaDetikIni;
    indeksDetik = (indeksDetik + 1) % JENDELA_CPM_DETIK;

    cpmTerakhir = hitungCpm();
    dosisTerakhir = hitungDosisUsvPerJam(cpmTerakhir);
    statusWaspadaTerakhir = tentukanWaspada(dosisTerakhir);

    tampilkanHasil(cpmTerakhir, dosisTerakhir,
                   statusWaspadaTerakhir);
    cetakLog(cpmTerakhir, dosisTerakhir, statusWaspadaTerakhir);
    if (statusWaspadaTerakhir) {
      bunyikanAlarm();
    }
  }

  // Klik tiap pulsa: cek perubahan totalPulsa di loop (bukan
  // di ISR) supaya tone tidak dipanggil dari interupsi.
  // Karena loop berjalan cepat, klik tertinggal paling lama
  // satu putaran loop — cukup untuk detak Geiger.
  static unsigned long totalPulsaKlikTerakhir = 0;
  if (totalPulsa != totalPulsaKlikTerakhir) {
    totalPulsaKlikTerakhir = totalPulsa;
    bunyikanKlik();
  }
}
