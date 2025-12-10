#!/usr/bin/env python3
"""
Convert bad_apple.txt to bad_apple_data.h
Embeds all frame data as a single C string constant safely.
"""

import sys

def convert_to_header(input_file, output_file):
    with open(input_file, 'r') as f:
        content = f.read()
    
    with open(output_file, 'w') as f:
        f.write("// Auto-generated Bad Apple data\n")
        f.write("// DO NOT EDIT - Generated from bad_apple.txt\n\n")
        f.write("#ifndef BAD_APPLE_DATA_H\n")
        f.write("#define BAD_APPLE_DATA_H\n\n")
        
        # Simpan ukuran asli data
        f.write(f"#define BAD_APPLE_SIZE {len(content)}\n\n")
        f.write("static const char BAD_APPLE_DATA[] = \n")
        
        # Buffer untuk baris saat ini
        current_line = ""
        line_limit = 4000  # Batas aman karakter per baris C
        
        for char in content:
            # Tentukan bentuk escape dari karakter ini
            escaped_char = ""
            if char == '\\':
                escaped_char = '\\\\'
            elif char == '"':
                escaped_char = '\\"'
            elif char == '\n':
                escaped_char = '\\n'
            elif char == '\r':
                escaped_char = '\\r'
            elif char == '\t':
                escaped_char = '\\t'
            elif 32 <= ord(char) < 127:
                escaped_char = char
            else:
                escaped_char = f'\\x{ord(char):02x}'
            
            # Cek apakah menambah karakter ini akan melebihi batas baris
            if len(current_line) + len(escaped_char) > line_limit:
                # Tulis baris yang sudah penuh ke file
                f.write(f'    "{current_line}"\n')
                current_line = ""
            
            # Tambahkan ke buffer
            current_line += escaped_char
            
        # Tulis sisa buffer terakhir
        if current_line:
            f.write(f'    "{current_line}";\n')
        else:
            f.write('    "";\n') # Handle edge case empty file
            
        f.write("\n#endif // BAD_APPLE_DATA_H\n")
    
    print(f"Generated {output_file}")
    print(f"  Total size: {len(content)} bytes")

if __name__ == "__main__":
    if len(sys.argv) < 3:
        print("Usage: python generate.py <input.txt> <output.h>")
        sys.exit(1)
    
    convert_to_header(sys.argv[1], sys.argv[2])