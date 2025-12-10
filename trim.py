import sys

# Target output sekitar 450KB agar aman di buffer 512KB
MAX_FRAMES = 416 

def trim_video():
    try:
        with open("src/bad_apple.txt", "r") as f:
            content = f.read()
    except:
        print("File src/bad_apple.txt tidak ditemukan!")
        return

    frames = content.split("--FRAME--")
    print(f"Total frame asli: {len(frames)}")

    # Ambil 400 frame pertama saja
    short_frames = frames[:MAX_FRAMES]
    new_content = "--FRAME--".join(short_frames)

    with open("src/bad_apple_short.txt", "w") as f:
        f.write(new_content)
    
    print(f"Berhasil dipotong menjadi {len(short_frames)} frame.")
    print("Disimpan ke: src/bad_apple_short.txt")

if __name__ == "__main__":
    trim_video()