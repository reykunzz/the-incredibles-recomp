# Yang Diperlukan dari Disc Game (`.rvz`)

File sumber di perangkatmu:
`Download/Disney-Pixar The Incredibles - Rise of the Underminer (USA).rvz`

**Jangan upload file `.rvz` atau `.dol` ke GitHub!** File tersebut hanya digunakan secara lokal (atau diimpor langsung di HP lewat Launcher).

## 1. File Utama untuk Bedah & Recompilation

| File di dalam disc | Tujuan | Verifikasi |
|---|---|---|
| `sys/main.dol` | Kode executable PowerPC utama game untuk static recompilation | **SHA-1:** `ef1087df2c1f04bf820b975483adf0d0d3f4d8bf` |
| `sys/boot.bin` | Header disc (Game ID `GIQE78`, nama game, entry offset) | Game ID harus `GIQE78` |
| `sys/bi2.bin` | Metadata region & memory disc | Opsional |
| `sys/apploader.img` | Loader awal GameCube | Opsional |
| `sys/fst.bin` | File System Table (daftar semua file aset di disc) | Berguna untuk mapping aset |

## 2. Daftar Folder Aset (`files/`)

Kita tidak butuh kamu mengirim asetnya — cukup kirim **daftar nama file & ukuran** (`tree` atau list teks) dari folder `files/` agar tahu struktur paket EvilEngine/RenderWare yang dipakai (`.HIP`, `.HOP`, `.BIK`, audio, dll).

## 3. Cara Ekstrak dengan Dolphin (Android/PC)

- **Dolphin Emulator (Android/PC):** Tekan lama game → **Properties** → **Filesystem** → extract `sys/main.dol` dan simpan ke `orig/GIQE78/sys/main.dol`.
- Atau di PC pakai CLI:
  ```bash
  dolphin-tool extract -i "Disney-Pixar The Incredibles - Rise of the Underminer (USA).rvz" -o extracted_disc
  ```

## 4. Verifikasi dengan Script

Jalankan script berikut di Termux atau PC:

```bash
python3 scripts/extract_disc_info.py path/ke/main.dol
```

Kirimkan output teks dari script tersebut ke chat kita berikutnya supaya kita bisa lanjut membedah struktur & konfigurasi recompilation-nya.
