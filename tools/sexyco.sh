#!/usr/bin/env bash
set -e

if [ $# -lt 1 ]; then
	echo "Use: $0 <file.asm|file.c> [bss_size]"
	exit 1
fi

SRC_FILE="$1"
EXT="${SRC_FILE##*.}"
BASE_NAME=$(basename "$SRC_FILE" ".$EXT")

OUT_DIR="./programs/SEXY"
OUT_FILE="$OUT_DIR/${BASE_NAME}.sexy"
TMP_DIR="./compifiles"
TMP_BIN="$TMP_DIR/sexy_tmp_$$.bin"

mkdir -p "$OUT_DIR" "$TMP_DIR"

write_u32() {
	printf "\\x$(printf '%02x' $(($1 & 0xFF)))"
	printf "\\x$(printf '%02x' $((($1 >> 8) & 0xFF)))"
	printf "\\x$(printf '%02x' $((($1 >> 16) & 0xFF)))"
	printf "\\x$(printf '%02x' $((($1 >> 24) & 0xFF)))"
}

if [ "$EXT" = "asm" ]; then
	BSS_SIZE="${2:-0}"
	TMP_ASM="$TMP_DIR/sexy_tmp_$$.asm"

	{
		echo "bits 32"
		echo "org 0x40000000"
		cat "$SRC_FILE"
	} > "$TMP_ASM"

	ENTRY_OFFSET=0

	nasm -f bin "$TMP_ASM" -o "$TMP_BIN"
	rm -f "$TMP_ASM"

elif [ "$EXT" = "c" ]; then
	TMP_OBJ="$TMP_DIR/sexy_tmp_$$.o"
	TMP_ELF="$TMP_DIR/sexy_tmp_$$.elf"

	gcc -m32 -ffreestanding -fno-pie -fno-stack-protector -O2 -w -c "$SRC_FILE" -o "$TMP_OBJ"
	ld -m elf_i386 --no-warn-rwx-segments -T ./tools/sexy_user.ld "$TMP_OBJ" -o "$TMP_ELF"

	BSS_SIZE=$(size -A "$TMP_ELF" | awk '/\.bss/ {print $2}')
	BSS_SIZE="${BSS_SIZE:-0}"

	objcopy -O binary "$TMP_ELF" "$TMP_BIN"

	MAIN_ADDR=$(nm "$TMP_ELF" | awk '$3 == "main" {print "0x"$1}')
	ENTRY_OFFSET=$((MAIN_ADDR - 0x40000000))

	rm -f "$TMP_OBJ" "$TMP_ELF"
else
	echo "Error: Unsupported extension .$EXT"
	exit 1
fi

CODE_SIZE=$(stat -c%s "$TMP_BIN")

{
	printf "SEXY"
	write_u32 "$ENTRY_OFFSET"
	write_u32 "$CODE_SIZE"
	write_u32 "$BSS_SIZE"
	dd if=/dev/zero bs=16 count=1 2>/dev/null
	cat "$TMP_BIN"
} > "$OUT_FILE"

rm -f "$TMP_BIN"
echo "Compiled ($EXT): $OUT_FILE (code_size=${CODE_SIZE}B, bss_size=${BSS_SIZE}B)"
