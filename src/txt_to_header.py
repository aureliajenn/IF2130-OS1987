#!/usr/bin/env python3
"""
Convert bad_apple.txt to C header file with embedded data
"""

import sys

def txt_to_c_header(input_file, output_file):
    print(f"Reading {input_file}...")
    
    with open(input_file, 'r', encoding='utf-8') as f:
        content = f.read()
    
    # Calculate size
    size = len(content)
    print(f"File size: {size} bytes ({size/1024:.2f} KB)")
    
    # Start writing header
    with open(output_file, 'w', encoding='utf-8') as out:
        out.write("// Auto-generated Bad Apple data\n")
        out.write("// DO NOT EDIT MANUALLY\n\n")
        out.write("#ifndef BAD_APPLE_DATA_H\n")
        out.write("#define BAD_APPLE_DATA_H\n\n")
        
        # Write size constant
        out.write(f"#define BAD_APPLE_SIZE {size}\n\n")
        
        # Write data array
        out.write("static char BAD_APPLE_DATA[] = {\n")
        
        # Convert to byte array (max 16 bytes per line)
        for i in range(0, len(content), 16):
            chunk = content[i:i+16]
            byte_str = ", ".join(f"0x{ord(c):02x}" for c in chunk)
            out.write(f"    {byte_str},\n")
            
            if (i // 16 + 1) % 100 == 0:
                print(f"  Progress: {i}/{size} bytes ({100*i/size:.1f}%)")
        
        # Add null terminator
        out.write("    0x00\n")
        out.write("};\n\n")
        out.write("#endif // BAD_APPLE_DATA_H\n")
    
    print(f"Generated {output_file}")
    print(f"Total bytes: {size}")

if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: python txt_to_header.py <bad_apple.txt> [output.h]")
        sys.exit(1)
    
    input_file = sys.argv[1]
    output_file = sys.argv[2] if len(sys.argv) > 2 else "bad_apple_data.h"
    
    txt_to_c_header(input_file, output_file)