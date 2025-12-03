# ✨🍥 OS1987 
A simple x86 operating system built from zero with the fighting spirit of senpai and kouhai, featuring a protected mode kernel and a custom scheduler. sugoi desu ne!

## 📜 List of Episodes (Daftar Isi)
1. [📜 List of Episodes (Daftar Isi)](#-list-of-episodes-daftar-isi)  
2. [🤓 Nakamas (Contributors)](#-nakamas-contributors)  
3. [🍡 Saa, ikuzo! (Getting Started)](#-saa-ikuzo-getting-started)  
4. [💻 Legion of Shell Commands](#-legion-of-shell-commands-)  
   - [⚔️ Arcana of the File Realm](#️-arcana-of-the-file-realm)  
   - [💫 Dominion of Process](#-dominion-of-process)  
   - [🧹 System Utilities](#-system-utilities)  
5. [🕰️ ChronoCore — Jantung Waktu Sang Dunia Buatan](#️-chronocore-jantung-waktu-sang-dunia-buatan)  
   - [✨ Fitur Utama](#-fitur-utama)  
   - [⭐ ChronoCore Attributes](#-chronocore-attributes)  
6. [🏛️ Arcane Architecture of OS1987](#️-arcane-architecture-of-os1987)  
   - [📁 Grimoire Struktur Data Kuno (EXT2 Filesystem)](#-grimoire-struktur-data-kuno-ext2-filesystem)  
   - [🔄 Process Management](#-process-management)  
   - [🖥️ Interactive Shell](#️-interactive-shell)
7. [✅ Chronicle of Completion — Status Perjalanan Sang Arsitek](#-chronicle-of-completion--status-perjalanan-sang-arsitek)  
8. [🙌 What an Absolute Cinema](#-what-an-absolute-cinema)


## 🤓 Nakamas (Contributors)
| Nama | NIM |
|------|-----|
| Stefani Angeline Oroh | 13524064 |
| Hakam Avicena Mustain | 13524075 |
| Muhammad Fakhry Zaki | 13524087 |
| Aurelia Jennifer Gunawan | 13524089 |

## 🍡 Saa, ikuzo! (Getting Started)
### 🍙 Pasang perlengkapannya dulu ya~!

```bash
# Untuk pengguna Ubuntu/Debian 🐧
sudo apt-get install build-essential nasm qemu-system-x86

# Untuk pengguna macOS yareu~! 🍎
brew install i686-elf-gcc nasm qemu
```

### 🛠️ Bangun & Jalankan OS Buatanmu Sendiri!
> [!NOTE]
> MacOS nakama~ 🗾  
> Jangan lupa mengganti Makefile dengan versi khusus macOS yang sudah disediakan, ya~

#### 🚧 Compile dulu dunia os1987-mu !
```bash
make build
```
#### 📦 Bentuk image untuk filesystem-nya
```bash
make disk
```

#### 📥 Masukkan program ke dalam dunia os1987-mu!
```bash
make insert-shell
make insert-clock
```

#### 🚀 Jalankan os1987 di QEMU-chan! (emulator pilihan para dewa-dewi)
```bash
make run
```

#### ⚡ Mau cepat dan praktis? Jalankan semuanya otomatis!
```bash
make run-all
```

#### 🧹 Bersih-bersih sisa compile (OS-mu harus tetap moe & rapi~)
```bash
make clean
```

## 💻 Legion of Shell Commands
### ⚔️ Arcana of the File Realm
```bash
ls                     # Lihat isi direktori ()
cat <file>             # Tampilkan isi file ()
mkdir <dirname>        # Buat folder baru ()
cd <dirname>           # Pindah ke dalam folder ()
cp <src> <dest>        # Salin file (kage bunshin no jutsu!)
rm <filename>          # Hapus file ()
mv <src> <dest>        # Pindah/rename file ()
touch <file> <content> # Buat file baru ()
find <filename>        # Cari file/folder ()
### 💫 Dominion of Process 
exec <program>         # Jalankan program ()
ps                     # Lihat semua proses aktif ()
kill <pid>             # Akhiri proses (yamete kudastop!)

### 🧹 System Utilities
clock                  # Tampilkan jam real-time (za warudo!)
clear                  # Bersihkan terminal ()
help                   # Lihat semua available command ()
```

## 🕰️ ChronoCore, Jantung Waktu Sang Dunia Buatan

Saksikan artefak unggulan kerajaan ini—mekanisme waktu yang berdetak dengan presisi iblis yang tertidur di inti mesin.

### ✨ Fitur Utama

- **Manifestation of Time**: Waktu real-time muncul di sudut layar, seperti HUD pahlawan terpilih
- **Shift of the Time Realms**: Zona waktu otomatis beresonansi ke GMT+7
- **Bound to the Ancient CMOS**: Mengambil waktu dari sumber primordial mesin
- **Shell-Controlled**: Dapat dipanggil atau disegel hanya dengan perintah

### ⭐ ChronoCore Attributes
- Format waktu HH:MM:SS
- Konversi otomatis ke GMT+7 realm
- Proses background yang abadi
- Fitur toggle on/off melalui perintah shell

## 🏛️ Arcane Architecture of OS1987
### 📁 Grimoire Struktur Data Kuno (EXT2 Filesystem)

- **Complete CRUD**: create, read, write, delete
- **Navigasi direktori** dengan manajemen inode yang tepat
- **Deteksi tipe entitas**: file atau folder
- **Operasi rekursif** untuk menaklukkan struktur file kompleks

### 🔄 Process Management

- **Multi-proses** dengan Round-Robin 
- **Ritual kelahiran & pemutusan proses**
- **Context switching** antara user & kernel
- **Perlindungan domain memori** melalui virtualisasi

### 🖥️ Interactive Shell

- **15+ built-in commands** untuk manajemen file dan sistem
- **Command parsing** dengan support argumen
- **Real-time input/output** handling
- **Error handling** dengan pesan yang deskriptif

## ✅ Chronicle of Completion — Status Perjalanan Sang Arsitek

<table border="1" cellpadding="8" cellspacing="0" style="border-collapse: collapse; width: 100%;"> <tr style="background-color: #f2f2f2;"> <th>Chapter</th> <th>Sub-chapter</th> <th>Status</th> </tr> <tr style="background-color: #ffffff;"> <td rowspan="3">Ch. 0 - Toolchain, Kernel, GDT</td> <td>0.1. Repository &amp; Toolchain</td> <td>complete</td> </tr> <tr style="background-color: #e7f3ff;"> <td>0.2. Kernel</td> <td>complete</td> </tr> <tr style="background-color: #ffffff;"> <td>0.3. Global Descriptor Table</td> <td>complete</td> </tr> <tr style="background-color: #e7f3ff;"> <td rowspan="4">Ch. 1 - Interrupt, Driver, File System</td> <td>1.0. Short Note: Kernel Development</td> <td>complete</td> </tr> <tr style="background-color: #ffffff;"> <td>1.1. Driver Text Framebuffer</td> <td>complete</td> </tr> <tr style="background-color: #e7f3ff;"> <td>1.2. Interrupt</td> <td>complete</td> </tr> <tr style="background-color: #ffffff;"> <td>1.3. Keyboard Driver</td> <td>complete</td> </tr> <tr style="background-color: #ffffff;"> <td rowspan="7">Ch. 2 - File System: EXT2 - IF2130 Edition</td> </tr> <tr style="background-color: #e7f3ff;"> <td>2.1. Disk Driver</td> <td>complete</td> </tr> <tr style="background-color: #ffffff;"> <td>2.2. Disk Image</td> <td>complete</td> </tr> <tr style="background-color: #e7f3ff;"> <td>2.3. Volatile &amp; Non-Volatile Memory</td> <td>complete</td> </tr> <tr style="background-color: #ffffff;"> <td>2.4. FS: Design of EXT2 - IF2130 Edition</td> <td>complete</td> </tr> <tr style="background-color: #e7f3ff;"> <td>2.5. FS: Initializer</td> <td>complete</td> </tr> <tr style="background-color: #ffffff;"> <td>2.6. FS: CRUD</td> <td>complete</td> </tr> <tr style="background-color: #e7f3ff;"> <td rowspan="3">Ch. 3 - Paging, User Mode, Shell</td> <td>3.1. Paging</td> <td>complete</td> </tr> <tr style="background-color: #ffffff%;"> <td>3.2. User Mode</td> <td>complete</td> </tr> <tr style="background-color: #e7f3ff%;"> <td>3.3. Shell</td> <td>complete</td> </tr> <tr style="background-color: #ffffff;"> <td rowspan="3">Ch. 4 - Process, Scheduler, Multitasking</td> <td>4.1. Process</td> <td>complete</td> </tr> <tr style="background-color: #e7f3ff%;"> <td>4.2. Scheduler</td> <td>complete</td> </tr> <tr style="background-color: #ffffff%;"> <td>4.3. Multitasking</td> <td>complete</td> </tr> </table>

## 🙌 What an Absolute Cinema
![os1987](other/mascot.jpg)

**IF2130 - Operating Systems**  
**Institut Teknologi Bandung (ITB)**  
**Semester 2025/2026**
