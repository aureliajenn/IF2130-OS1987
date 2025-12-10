from PIL import Image
import numpy as np
import sys
import os
import subprocess

def check_ffmpeg():
    from shutil import which
    return which('ffmpeg') is not None

if len(sys.argv) < 3:
    print("Usage: python convert_bad_apple_optimized.py <input_video> <output_txt> [cols] [rows] [fps] [duration_seconds]")
    sys.exit(1)

input_vid = sys.argv[1]
output_txt = sys.argv[2]
cols = int(sys.argv[3]) if len(sys.argv) > 3 else 48
rows = int(sys.argv[4]) if len(sys.argv) > 4 else 18
target_fps = int(sys.argv[5]) if len(sys.argv) > 5 else 10
duration = int(sys.argv[6]) if len(sys.argv) > 6 else 15

if not os.path.exists(input_vid):
    print(f"Input video not found: {input_vid}")
    sys.exit(1)

if not check_ffmpeg():
    print("ffmpeg not found in PATH. Please install ffmpeg and try again.")
    sys.exit(1)

tmp_dir = "tmp_frames"
if os.path.exists(tmp_dir):
    for f in os.listdir(tmp_dir):
        try:
            os.remove(os.path.join(tmp_dir, f))
        except:
            pass
else:
    os.makedirs(tmp_dir, exist_ok=True)

# Build ffmpeg command
cmd = ["ffmpeg", "-y", "-i", input_vid]
if duration is not None:
    cmd += ["-t", str(duration)]
cmd += ["-r", str(target_fps), os.path.join(tmp_dir, "frame_%05d.png")]

print("Running:", " ".join(cmd))
subprocess.check_call(cmd)

# Simplified ASCII gradient (fewer chars = smaller file)
chars = "@#*+=-:. "

frame_files = sorted([f for f in os.listdir(tmp_dir) if f.endswith('.png')])

if len(frame_files) == 0:
    print("No frames extracted - check ffmpeg output")
    sys.exit(1)

total_size = 0
with open(output_txt, "w", encoding="utf-8") as out:
    first = True
    for frame_idx, fname in enumerate(frame_files):
        path = os.path.join(tmp_dir, fname)
        im = Image.open(path).convert("L")
        im = im.resize((cols, rows))
        arr = np.array(im)
        
        lines = []
        for y in range(rows):
            line_chars = []
            for x in range(cols):
                val = int(arr[y, x])
                idx = int(val / 255 * (len(chars) - 1))
                line_chars.append(chars[idx])
            
            # Strip trailing spaces to reduce file size
            line = "".join(line_chars).rstrip()
            lines.append(line)
        
        if not first:
            out.write("\n--FRAME--\n")
        first = False
        
        frame_text = "\n".join(lines)
        out.write(frame_text)
        total_size += len(frame_text)
        
        if (frame_idx + 1) % 10 == 0:
            print(f"Processed {frame_idx + 1}/{len(frame_files)} frames...")

print(f"\nComplete!")
print(f"Output: {output_txt}")
print(f"Frames: {len(frame_files)}")
print(f"Size: {total_size} bytes (~{total_size//1024}KB)")
print(f"Avg per frame: {total_size//len(frame_files)} bytes")