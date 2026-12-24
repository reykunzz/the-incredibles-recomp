# Panduan Termux: Push ke GitHub (`reykunzz/the-incredibles-recomp`)

Pastikan kamu sudah membuat repo kosong bernama **`the-incredibles-recomp`** di akun GitHub **`reykunzz`** (jangan centang README/gitignore di GitHub).

```bash
# 1. Install tools yang dibutuhkan di Termux
pkg update && pkg upgrade -y
pkg install git unzip python -y

# 2. Izinkan akses penyimpanan HP
termux-setup-storage

# 3. Ekstrak zip proyek yang sudah didownload
cd ~
unzip -o ~/storage/downloads/the-incredibles-recomp.zip -d ~/the-incredibles-recomp-tmp
mv ~/the-incredibles-recomp-tmp/the-incredibles-recomp ~/the-incredibles-recomp
rm -rf ~/the-incredibles-recomp-tmp
cd ~/the-incredibles-recomp

# 4. Inisialisasi Git & commit pertama
git init -b main
git config user.name "reykunzz"
git config user.email "reykunzz@users.noreply.github.com"
git add .
git commit -m "Initial scaffold: Android launcher, GIQE78 config, GitHub Actions CI"

# 5. Push ke GitHub (masukkan Personal Access Token saat diminta password)
git remote add origin https://github.com/reykunzz/the-incredibles-recomp.git
git push -u origin main
```

Setelah push selesai, buka `https://github.com/reykunzz/the-incredibles-recomp/actions` untuk melihat build APK otomatisnya.
