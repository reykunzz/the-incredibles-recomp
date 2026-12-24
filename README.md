# The Incredibles: Rise of the Underminer — Recomp (Android)

Proyek port native (static recompilation) **Disney-Pixar: The Incredibles - Rise of the Underminer (GameCube, USA — `GIQE78`)** ke Android (`arm64-v8a`), lengkap dengan aplikasi **Android Launcher** dan pipeline build **GitHub Actions**.

- **Referensi decompilation:** [`seilc/rotu`](https://github.com/seilc/rotu)
- **Referensi arsitektur static recompilation & Android:** [`ogdanimal/SkiesOfArcadiaLegends-Recomp`](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp)
- **Repo:** `https://github.com/reykunzz/the-incredibles-recomp`

> **Penting:** Repository ini **tidak** menyertakan file game, `main.dol`, ISO/RVZ, maupun aset berhak cipta. Kamu wajib memakai salinan disc milikmu sendiri (*Bring Your Own Disc*).

## Struktur Proyek

```text
the-incredibles-recomp/
├── .github/workflows/build-android.yml   # Build APK otomatis di GitHub Actions
├── android/                              # Aplikasi Android Launcher (Kotlin + CMake NDK)
├── config/GIQE78/                        # Konfigurasi game ID, SHA-1, & catatan simbol
├── docs/TERMUX_PUSH.md                   # Perintah Termux untuk push ke GitHub
├── patches/                              # Tempat patch recompilation (EvilEngine / RW)
├── scripts/
│   ├── extract_disc_info.py              # Cek SHA-1 & header GameCube main.dol
│   └── fetch_upstream.sh                 # Clone referensi rotu & SoAL-Recomp
├── standalone/                           # Kerangka runtime C++20 (siap integrasi DolRecomp/Aurora)
├── .recomp.json                          # Metadata proyek recompilation
└── DISC_REQUIREMENTS.md                  # Daftar file yang dibutuhkan dari disc RVZ
```

## Status Saat Ini (Scaffold v0.1)

- [x] Struktur proyek & konfigurasi `GIQE78` (`main.dol` SHA-1 terverifikasi)
- [x] Aplikasi Android Launcher (SAF disc picker, verifikasi SHA-1 `main.dol`, pilihan renderer & kontrol)
- [x] Native CMake + JNI bridge (`arm64-v8a`)
- [x] GitHub Actions CI untuk build Debug APK
- [ ] Ekstraksi `sys/main.dol` & analisis fungsi dari `seilc/rotu`
- [ ] Integrasi static recompiler (`DolRecomp` / `ModernGekko`)
- [ ] Integrasi backend grafis (`Aurora` / `Dawn` WebGPU atau Vulkan/GLES) & audio

## Build APK via GitHub Actions

1. Push repo ini ke `https://github.com/reykunzz/the-incredibles-recomp` (lihat [`docs/TERMUX_PUSH.md`](docs/TERMUX_PUSH.md)).
2. Buka tab **Actions** di GitHub.
3. Workflow **Build Android Launcher** akan otomatis berjalan dan menghasilkan artifact `app-debug.apk`.
