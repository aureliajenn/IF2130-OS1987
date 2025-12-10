# Compiler & linker
ASM           = nasm
LIN           = ld
CC            = gcc

# Directory
SOURCE_FOLDER = src
OUTPUT_FOLDER = bin
ISO_NAME      = OS2025
DISK_NAME = storage

# Flags
WARNING_CFLAG = -Wall -Wextra -Werror
DEBUG_CFLAG   = -fshort-wchar -g
STRIP_CFLAG   = -nostdlib -fno-stack-protector -nostartfiles -nodefaultlibs -ffreestanding
CFLAGS        = $(DEBUG_CFLAG) $(WARNING_CFLAG) $(STRIP_CFLAG) -m32 -c -I$(SOURCE_FOLDER)
AFLAGS        = -f elf32 -g -F dwarf
LFLAGS        = -T $(SOURCE_FOLDER)/linker.ld -melf_i386

run: all
	@qemu-system-i386 -s -S -drive file=bin/storage.bin,format=raw,if=ide,index=0,media=disk -cdrom $(OUTPUT_FOLDER)/$(ISO_NAME).iso
		
all: build
build: iso
clean:
	rm -rf *.o *.iso $(OUTPUT_FOLDER)/kernel

kernel:
	@$(ASM) $(AFLAGS) $(SOURCE_FOLDER)/kernel-entrypoint.s -o $(OUTPUT_FOLDER)/kernel-entrypoint.o
	@$(ASM) $(AFLAGS) $(SOURCE_FOLDER)/scheduler/context-switch.s -o $(OUTPUT_FOLDER)/context-switch.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/kernel.c -o $(OUTPUT_FOLDER)/kernel.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/cpu/gdt.c -o $(OUTPUT_FOLDER)/gdt.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/cpu/portio.c -o $(OUTPUT_FOLDER)/portio.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/text/framebuffer.c -o $(OUTPUT_FOLDER)/framebuffer.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/text/kernel_text.c -o $(OUTPUT_FOLDER)/kernel_text.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/cpu/interrupt.c -o $(OUTPUT_FOLDER)/interrupt.o	
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/stdlib/string.c -o $(OUTPUT_FOLDER)/string.o
	@$(ASM) $(AFLAGS) $(SOURCE_FOLDER)/cpu/intsetup.s -o $(OUTPUT_FOLDER)/intsetup.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/driver/keyboard.c -o $(OUTPUT_FOLDER)/keyboard.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/cpu/idt.c -o $(OUTPUT_FOLDER)/idt.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/driver/disk.c -o $(OUTPUT_FOLDER)/disk.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/filesystem/ext2.c -o $(OUTPUT_FOLDER)/ext2.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/memory/paging.c -o $(OUTPUT_FOLDER)/paging.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/process/process.c -o $(OUTPUT_FOLDER)/process.o  
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/scheduler/scheduler.c -o $(OUTPUT_FOLDER)/scheduler.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/driver/cmos.c -o $(OUTPUT_FOLDER)/cmos.o
	@$(CC) $(CFLAGS) $(SOURCE_FOLDER)/clock.c -o $(OUTPUT_FOLDER)/clock.o

	@$(LIN) $(LFLAGS) bin/*.o -o $(OUTPUT_FOLDER)/kernel
	@echo Linking object files and generate elf32...
	@rm -f *.o

disk:
	@qemu-img create -f raw $(OUTPUT_FOLDER)/$(DISK_NAME).bin 4M

iso: kernel
	@mkdir -p $(OUTPUT_FOLDER)/iso/boot/grub
	@cp $(OUTPUT_FOLDER)/kernel     $(OUTPUT_FOLDER)/iso/boot/
	@cp other/grub1                 $(OUTPUT_FOLDER)/iso/boot/grub/
	@cp $(SOURCE_FOLDER)/menu.lst   $(OUTPUT_FOLDER)/iso/boot/grub/
	@genisoimage -R -b boot/grub/grub1 -no-emul-boot -boot-load-size 4 -A os -input-charset utf8 -quiet -boot-info-table -o $(OUTPUT_FOLDER)/OS2025.iso $(OUTPUT_FOLDER)/iso

inserter:
	@$(CC) -Wno-builtin-declaration-mismatch -g -I$(SOURCE_FOLDER) \
		$(SOURCE_FOLDER)/stdlib/string.c \
		$(SOURCE_FOLDER)/filesystem/ext2.c \
		$(SOURCE_FOLDER)/external/external-inserter.c \
		-o $(OUTPUT_FOLDER)/inserter

user-shell:
	@$(ASM) $(AFLAGS) $(SOURCE_FOLDER)/crt0.s -o crt0.o
	@$(CC)  $(CFLAGS) -fno-pie $(SOURCE_FOLDER)/user-shell.c -o user-shell.o
	@$(CC)  $(CFLAGS) -fno-pie $(SOURCE_FOLDER)/stdlib/string.c -o string.o
	@$(LIN) -T $(SOURCE_FOLDER)/user-linker.ld -melf_i386 --oformat=binary \
		crt0.o user-shell.o string.o -o $(OUTPUT_FOLDER)/shell
	@echo Linking object shell object files and generate flat binary...
	@$(LIN) -T $(SOURCE_FOLDER)/user-linker.ld -melf_i386 --oformat=elf32-i386 \
		crt0.o user-shell.o string.o -o $(OUTPUT_FOLDER)/shell_elf
	@echo Linking object shell object files and generate ELF32 for debugging...
	@size --target=binary $(OUTPUT_FOLDER)/shell
	@rm -f *.o

insert-shell: inserter user-shell
	@echo Inserting shell into root directory...
	@cd $(OUTPUT_FOLDER); ./inserter shell 2 $(DISK_NAME).bin
	@echo Shell insertion complete...

hello-world:
	@$(ASM) $(AFLAGS) $(SOURCE_FOLDER)/crt0.s -o crt0.o
	@$(CC)  $(CFLAGS) -fno-pie $(SOURCE_FOLDER)/hello-world.c -o hello-world.o
	@$(LIN) -T $(SOURCE_FOLDER)/user-linker.ld -melf_i386 --oformat=binary \
		crt0.o hello-world.o -o $(OUTPUT_FOLDER)/hello
	@echo Linking hello object files and generate flat binary...
	@$(LIN) -T $(SOURCE_FOLDER)/user-linker.ld -melf_i386 --oformat=elf32-i386 \
		crt0.o hello-world.o -o $(OUTPUT_FOLDER)/hello_elf
	@echo Linking hello object files and generate ELF32 for debugging...
	@size --target=binary $(OUTPUT_FOLDER)/hello
	@rm -f *.o

snake:
	@$(ASM) $(AFLAGS) $(SOURCE_FOLDER)/crt0.s -o crt0.o
	@$(CC)  $(CFLAGS) -fno-pie $(SOURCE_FOLDER)/snake.c -o snake.o
	@$(LIN) -T $(SOURCE_FOLDER)/user-linker.ld -melf_i386 --oformat=binary \
		crt0.o snake.o -o $(OUTPUT_FOLDER)/snake
	@echo Linking snake object files and generate flat binary...
	@$(LIN) -T $(SOURCE_FOLDER)/user-linker.ld -melf_i386 --oformat=elf32-i386 \
		crt0.o snake.o -o $(OUTPUT_FOLDER)/snake_elf
	@echo Linking snake object files and generate ELF32 for debugging...
	@size --target=binary $(OUTPUT_FOLDER)/snake
	@rm -f *.o

bad_apple: bad_apple.o
	$(LD) $(LDFLAGS) -T $(LINKER_SCRIPT) $(CUSTOM_OBJS) bad_apple.o -o bad_apple
	size bad_apple

bad_apple.o: bad_apple.c
	$(CC) $(CFLAGS) -c bad_apple.c -o bad_apple.o

insert-hello: inserter hello-world
	@echo Inserting hello into root directory...
	@cd $(OUTPUT_FOLDER); ./inserter hello 2 $(DISK_NAME).bin
	@echo Hello insertion complete...

insert-snake: inserter snake
	@echo Inserting snake into root directory...
	@cd $(OUTPUT_FOLDER); ./inserter snake 2 $(DISK_NAME).bin
	@echo Snake insertion complete...

insert-all: insert-shell insert-hello insert-snake
	@echo All programs inserted successfully!

# ===== Bad Apple Video Setup =====

# Compile bad_apple program
USER_PROG_DIR = bin/user
BAD_APPLE_SRC = src/bad_apple.c
BAD_APPLE_BIN = $(USER_PROG_DIR)/bad_apple

# Compile bad_apple as user program
$(BAD_APPLE_BIN): $(BAD_APPLE_SRC)
	@mkdir -p $(USER_PROG_DIR)
	@echo "Compiling Bad Apple player..."
	$(CC) $(CFLAGS) -fno-pie -static -m32 -nostdlib -fno-builtin \
		-nostartfiles -T src/linker.ld $(BAD_APPLE_SRC) -o $(BAD_APPLE_BIN)
	@echo "Bad Apple compiled successfully!"

# Insert bad_apple.txt to filesystem (assuming inserter tool exists)
# Format: inserter <src_file> <inode_parent> <dest_name> <disk_image>
DISK_IMAGE ?= storage.bin

insert-badapple-txt:
	@echo "Inserting bad_apple.txt to filesystem..."
	@if [ ! -f "bad_apple.txt" ]; then \
		echo "ERROR: bad_apple.txt not found!"; \
		echo "Please run: python src/convert_bad_apple.py <video> bad_apple.txt 60 20 12 20"; \
		exit 1; \
	fi
	@if [ ! -f "$(DISK_IMAGE)" ]; then \
		echo "ERROR: Disk image $(DISK_IMAGE) not found!"; \
		echo "Please create disk image first with: make disk"; \
		exit 1; \
	fi
	@if [ -f "bin/inserter" ]; then \
		./bin/inserter bad_apple.txt 2 bad_apple.txt $(DISK_IMAGE); \
	elif [ -f "src/tools/inserter" ]; then \
		./src/tools/inserter bad_apple.txt 2 bad_apple.txt $(DISK_IMAGE); \
	elif [ -f "inserter" ]; then \
		./inserter bad_apple.txt 2 bad_apple.txt $(DISK_IMAGE); \
	else \
		echo "ERROR: inserter tool not found!"; \
		echo "Please compile inserter first with: make inserter"; \
		exit 1; \
	fi

# Insert bad_apple binary to filesystem
# Format: inserter <src_file> <inode_parent> <dest_name> <disk_image>
insert-badapple-bin: $(BAD_APPLE_BIN)
	@echo "Inserting bad_apple binary to filesystem..."
	@if [ ! -f "$(DISK_IMAGE)" ]; then \
		echo "ERROR: Disk image $(DISK_IMAGE) not found!"; \
		exit 1; \
	fi
	@if [ -f "bin/inserter" ]; then \
		./bin/inserter $(BAD_APPLE_BIN) 2 bad_apple $(DISK_IMAGE); \
	elif [ -f "src/tools/inserter" ]; then \
		./src/tools/inserter $(BAD_APPLE_BIN) 2 bad_apple $(DISK_IMAGE); \
	elif [ -f "inserter" ]; then \
		./inserter $(BAD_APPLE_BIN) 2 bad_apple $(DISK_IMAGE); \
	else \
		echo "ERROR: inserter tool not found!"; \
		exit 1; \
	fi

# Complete bad apple setup (compile + insert)
setup-badapple: $(BAD_APPLE_BIN) insert-badapple-txt insert-badapple-bin
	@echo ""
	@echo "=========================================="
	@echo "  Bad Apple Setup Complete!"
	@echo "=========================================="
	@echo "Run your OS and type 'badapple' to play"
	@echo ""

# Clean bad apple files
clean-badapple:
	@rm -f $(BAD_APPLE_BIN)
	@echo "Bad Apple files cleaned"

.PHONY: insert-badapple-txt insert-badapple-bin setup-badapple clean-badapple