#!/usr/bin/env python3
"""
Generate C code with hardcoded Bad Apple frames for user-shell.c
"""

from PIL import Image
import sys
import os
import subprocess

def check_ffmpeg():
    from shutil import which
    return which('ffmpeg') is not None

if len(sys.argv) < 2:
    print("Usage: python generate_c_frames.py <input_video> [cols] [rows] [fps] [duration] [max_frames]")
    print("Example: python generate_c_frames.py bad_apple.mp4 50 15 8 10 80")
    sys.exit(1)

input_vid = sys.argv[1]
cols = int(sys.argv[2]) if len(sys.argv) > 2 else 50
rows = int(sys.argv[3]) if len(sys.argv) > 3 else 15
target_fps = int(sys.argv[4]) if len(sys.argv) > 4 else 8
duration = int(sys.argv[5]) if len(sys.argv) > 5 else 10
max_frames = int(sys.argv[6]) if len(sys.argv) > 6 else 80

if not os.path.exists(input_vid):
    print(f"Input video not found: {input_vid}")
    sys.exit(1)

if not check_ffmpeg():
    print("ffmpeg not found in PATH. Please install ffmpeg.")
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

# Extract frames
cmd = ["ffmpeg", "-y", "-i", input_vid, "-t", str(duration), 
       "-r", str(target_fps), os.path.join(tmp_dir, "frame_%05d.png")]

print("Extracting frames...")
subprocess.check_call(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

# ASCII gradient
chars = "@#*+=-:. "

frame_files = sorted([f for f in os.listdir(tmp_dir) if f.endswith('.png')])[:max_frames]

if len(frame_files) == 0:
    print("No frames extracted!")
    sys.exit(1)

print(f"Processing {len(frame_files)} frames...")

output_file = "badapple_frames.c"

with open(output_file, "w", encoding="utf-8") as out:
    out.write("// Auto-generated Bad Apple frames\n")
    out.write("// Add this to user-shell.c\n\n")
    out.write("static const char *badapple_frames[] = {\n")
    
    for idx, fname in enumerate(frame_files):
        path = os.path.join(tmp_dir, fname)
        im = Image.open(path).convert("L")
        im = im.resize((cols, rows))
        arr = im.getdata()
        
        out.write(f'    // Frame {idx}\n')
        out.write('    "')
        
        pixel_idx = 0
        for y in range(rows):
            for x in range(cols):
                val = arr[pixel_idx]
                char_idx = int(val / 255 * (len(chars) - 1))
                char = chars[char_idx]
                
                # Escape special characters
                if char == '\\':
                    out.write('\\\\')
                elif char == '"':
                    out.write('\\"')
                else:
                    out.write(char)
                
                pixel_idx += 1
            
            out.write('\\n')
            
            # Break into multiple lines for readability
            if y < rows - 1:
                out.write('"\n    "')
        
        out.write('",\n')
        
        if (idx + 1) % 10 == 0:
            print(f"  Processed {idx + 1}/{len(frame_files)} frames")
    
    out.write("};\n\n")
    out.write(f"#define BADAPPLE_FRAME_COUNT {len(frame_files)}\n")
    out.write(f"#define BADAPPLE_FPS {target_fps}\n")
    out.write(f"#define BADAPPLE_FRAME_DELAY_MS (1000 / BADAPPLE_FPS)\n")

print(f"\nDone! Generated {output_file}")
print(f"Total frames: {len(frame_files)}")
print(f"Estimated code size: ~{len(frame_files) * cols * rows} bytes")
print(f"\nCopy the contents of {output_file} into your user-shell.c")
print(f"Replace the existing badapple_frames[] array")