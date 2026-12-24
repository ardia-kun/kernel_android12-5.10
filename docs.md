# Perubahan kernel untuk Advan X1: optimasi dan driver Flyme 12.7

Terakhir diperbarui: 24 Desember 2026.

- **Target:** Advan X1, MT6789 (Helio G99), GKI android12-5.10.
- **Acuan driver:** hasil pindai OTA Flyme 12.7.0.0A.
- **Dasar:** branch `crown-main` (`15764f3c7`).

> **PENTING: jangan pernah merge `driver-flyme` ke `crown-main`.**
>
> Branch ini khusus untuk ROM Flyme. `crown-main` dipakai rilis otomatis KernelGKI-Compiler, jadi apa pun yang masuk ke sana langsung ikut dirilis. Kalau optimasinya mau dibawa ke `crown-main`, ambil dari `optimasi-memori`, bukan dari branch ini.

## Sumber dan build

| Hal | Nilai |
|---|---|
| Repo | https://github.com/ardia-kun/kernel_android12-5.10 |
| Branch | `driver-flyme` (commit `6c10186e2`) |
| Urutan branch | `crown-main` -> `optimasi-6x-7x` -> `optimasi-memori` -> `driver-flyme` |
| Build | https://github.com/ardia-kun/KernelGKI-Compiler/actions/runs/51293465024 (berhasil) |

Build ulang:

```sh
gh workflow run build-gki-5.10.yml -R ardia-kun/KernelGKI-Compiler --ref main \
  -f kernel_branch=driver-flyme -f enable_ksu=official
```

## Optimasi

| Commit | Isi |
|---|---|
| `c36dce745` | dma-fence: jalur cepat saat menggabungkan satu fence |
| `1d4911f85`, `7905298d8` | `access()` tidak menyalin kredensial kalau tidak perlu |
| `c1f63e604` | Pencarian fd kosong lebih cepat |
| `0b4cc3b25` | f2fs: hindari penyusutan cache yang tidak perlu |
| `1b78ec93b`, `12aaaaf02`, `8433d80c6`, `64e99b281`, `47a5bf9ef` | Kcompressd: kompresi zram dikerjakan thread terpisah dari kswapd |
| `a72300a35`, `11615103f` | zram dan zsmalloc memakai `copy_page` |
| `656dedf6d` | Cache khusus untuk alokasi kecil binder |
| `1f93cffb5` | Cache khusus untuk `sync_file` |
| `430ae3c60` | kernfs: tanpa alokasi memori untuk tulisan kecil |
| `7bac810d0` | dcache: pencarian nama lebih ringkas |
| `eca6ac51e` | Perapian backport kcompressd dan cache binder |
| `7a26a3e36` | clk: peringatan `clk_core_unprepare` hanya muncul sekali |

Sampai `47a5bf9ef` sudah boot di HP asli: `kcompressd0` berjalan, tidak ada ketidakcocokan CRC modul, dan tidak ada BUG atau Oops.

## Driver Flyme

| Commit | Isi | File |
|---|---|---|
| `65802a35e` | Alias `smartswap_stat_snap` | `drivers/block/zram/zram_drv.c` |
| `709728022` | Node `/sys/class/meizu` dan `/proc/mz_info` | `drivers/oplus/meizu_compat.c` |
| `6c10186e2` | Proteksi grup `mz_protect_*` | `mm/memcontrol.c` |
| `89bc9d102` | Redam uevent `cw-bat` dan pencarian `sc854x` | `power_supply_core.c`, `i2c-core-base.c` |
| `d0575ac0e` | Node perekam setelan sentuh | `drivers/oplus/meizu_compat.c` |

Konfigurasi: `CONFIG_ADVAN_X1_QUIRKS=y`, `CONFIG_MEIZU_COMPAT=y`, dan `CONFIG_MEIZU_MM_PROTECT=y`, sudah ada di `gki_defconfig`. Tidak ada struktur kernel yang berubah, jadi modul vendor lama tetap cocok.

## Node yang tersedia

| Node | Isi | Sumber |
|---|---|---|
| `/sys/class/meizu/cpu_temp/temp` | Suhu SoC | thermal zone `soc_max` |
| `/sys/class/meizu/pcb_temp/temp`, `pcb_temp/pcb_temp` | Suhu papan | thermal zone `ap_ntc` |
| `/sys/class/meizu/charger/battery/soh`, `charger/wired/soh` | Kesehatan baterai, 0-100 | `charge_full` dibagi `charge_full_design` dari power supply `battery` |
| `/proc/mz_info/model_name` | Nama model | device tree |
| `/proc/mz_info/soc_version` | Nama SoC, huruf besar | device tree |
| `/sys/class/meizu/tp/gesture_control` | Perekam tulisan Flyme, dalam heksadesimal | Flyme |
| `/sys/class/meizu/main_tp/sleep`, `main_tp/screen_mode_node` | Perekam, sama seperti di atas | Flyme |
| `/sys/block/zram0/smartswap_stat_snap` | Sama dengan `hybridswap_stat_snap` | HybridSwap |

- Suhu memakai **miliderajat Celsius** (45000 = 45 derajat). Satuan asli Meizu belum bisa dipastikan. Kalau angka di Flyme salah 1000 kali lipat, ubah pembaginya di `mz_zone_emit()`.
- Kalau sumbernya tidak ada, node menjawab error dan tidak mengarang angka.
- Zona suhu bisa diganti lewat cmdline kernel: `meizu_compat.cpu_zone=` dan `meizu_compat.pcb_zone=`.

## Gestur layar mati

Node sentuh di atas **hanya merekam**, belum mengubah panel. Format Meizu belum diketahui dan driver `chipone-tddi` hanya ada sebagai modul jadi.

- Panel hanya mendukung **ketuk dua kali**. Tulis `1` ke `/sys/devices/platform/common_node/gesture` untuk menyalakan, `0` untuk mematikan.
- Setiap nilai baru muncul di `dmesg | grep meizu_compat`, dan `poll()` di node itu terbangun.
- Langkah berikutnya: nyala-matikan setelan ketuk dua kali di Flyme, catat nilainya, lalu buat jembatannya di `cos17d` atau rc.

## Peredam modul vendor

- **`cw-bat`:** uevent hanya dikirim kalau persen, status, kesehatan, keberadaan baterai, atau suhu (1 derajat) berubah, dan paling lambat tiap 60 detik. `battery` tidak disentuh.
- **`sc854x`:** setelah 20 kali tanpa jawaban di alamat `0x6a`, hanya satu percobaan per 30 detik yang sampai ke bus. Kalau chip pernah menjawab, pembatasan tidak berlaku, jadi varian yang memakai `sc854x` tetap aman. Modulnya masih menulis `No sc854x device found!` ke log.

## MGLRU (branch terpisah `uji-mglru`)

Berisi semua isi `driver-flyme` ditambah MGLRU. Seri aslinya menggeser field yang bisa dibaca modul vendor, misalnya `vm_stat` dan `nodeinfo`. Di branch ini semua data MGLRU dipindah ke ujung struktur, dan perbandingan `pahole` menunjukkan tidak ada field lama yang bergeser.

Kernel bisa mencatat `disagrees about version of symbol` untuk modul vendor karena CRC-nya berubah. Di kernel ini itu hanya peringatan.

Matikan tanpa ganti kernel: `echo n > /sys/kernel/mm/lru_gen/enabled`.

## Smart ZRAM

Node `/dev/memcg/memory.*` yang dipakai `init.meizu.smart_zram.rc` dan `.sh` sudah disediakan HybridSwap di kernel ini. Yang **tidak ada** hanya `memory.lat_loglevel`. Baris yang menulis ke sana akan gagal, sisanya jalan.

Kedua skrip itu ada di vendor Meizu, bukan di system. Vendor Advan tidak memilikinya, jadi pengaturan swap tetap mengikuti vendor yang dipakai.

## Proteksi memori

`flyme_tuning.rc` sudah membuat grupnya, tidak perlu skrip tambahan.

| Grup | Efek |
|---|---|
| `mz_protect_all` | Baru di-reclaim kalau grup lain sudah habis. Batasnya seperempat RAM |
| `mz_protect_filepages` | Halaman anonim diambil lebih dulu, jadi cache file bertahan lebih lama (swappiness 200) |
| `mz_protect_anon` | Sudah cukup dari `flyme_tuning.rc` (swappiness 0) |

Hanya berlaku untuk grup tepat di bawah `/dev/memcg`. ROM lain tidak terpengaruh.

## Yang perlu dikerjakan di sisi ROM

1. **SELinux.** Label `/proc/mz_info/*` sudah ada di `system_ext_sepolicy.cil` Flyme. Label `/sys/class/meizu` ada di vendor Meizu, jadi tidak ikut terbawa. Kalau logcat menunjukkan `avc: denied` di sana, tambahkan aturan `genfscon sysfs "/devices/virtual/meizu"` beserta izinnya.
2. **`/dev/block/by-name/mzkv`.** Tidak dibuat di kernel. Lihat logcat boot pertama dulu.
3. **`hlos_chg_disable`.** Hubungkan dari userspace ke `/sys/class/factory_charger/cmd_charge_disable`, seperti yang dilakukan `cos17d`.

## Sengaja tidak dibuat

| Node | Alasan |
|---|---|
| `imei1`, `imei2`, `meid`, `sn`, `psn`, `net_sn`, `socuid`, `bl_unlock` | Identitas perangkat, tidak boleh diisi nilai palsu |
| `/dev/mz_rpmb_ctl` | Berisiko, dan bukan sesuatu yang boleh ditulis sembarangan |
| `main_tp/*` lainnya, misalnya mode game | Butuh source `chipone-tddi`, yang ada hanya modul jadi |
| `hlos_chg_disable` | Node kosong akan membuat Flyme mengira pengisian sudah berhenti |
| `discharge_cur`, `wired_level`, `cmd_discharging`, `ups_mode` | Arti dan satuannya belum diketahui |
| `/proc/mz_net/wakeup_data`, `meizu_sleep_stats` | Format isinya belum diketahui |
| `lcm/display/llp`, `acc/*`, `ps/*` | Fungsi atau formatnya belum pasti |
| Modul bagian C (`mz_bsp_sched_assist`, dan lain-lain) | Butuh vendor hook kernel 6.6 |
| Bagian D | Tidak ada perangkat kerasnya |

## Status uji driver Flyme

| Uji | Hasil |
|---|---|
| Kompilasi file yang berubah | Lolos tanpa peringatan |
| Boot di QEMU (konfigurasi dipangkas, tanpa LTO/CFI) | Semua node muncul |
| Proteksi `mz_protect_all` di bawah tekanan memori | Lolos: 0 MB ke swap, grup biasa 40 MB |
| Peredam `cw-bat` dan `sc854x` (perangkat tiruan di QEMU) | Lolos |
| MGLRU di QEMU dengan `DEBUG_VM` dan `PROVE_LOCKING` | Lolos: tidak ada data rusak, BUG, atau peringatan |
| Angka suhu dan SOH di HP asli | **Belum diuji** |
| Build GKI penuh (LTO dan CFI) | Berhasil |
| Boot dan pemakaian di HP asli | **Belum diuji** |
| Flyme membaca node ini | **Belum diuji** |

Cek di HP setelah flash:

```sh
su -c 'cd /sys/class/meizu; grep . cpu_temp/temp pcb_temp/temp charger/battery/soh /proc/mz_info/*' </dev/null 2>&1 | cat
```
