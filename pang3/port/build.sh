#!/bin/bash
# Pang!3 32X M4 integration build (plain 4MB, gfx LZ, no SSF). Private research only.
set -e
cd "$(dirname "$0")"
PN="$HOME/workspace/rusty-port/pang3-32x"
B=build
mkdir -p $B
SH=${SH2_TC_BIN:-$HOME/workspace/tools/sh-elf-ubuntu/root/usr/bin}
M68K=${M68K_TC_BIN:-$HOME/workspace/tools/m68k-ubuntu/root/usr/bin}
export LD_LIBRARY_PATH=$HOME/workspace/tools/m68k-ubuntu/root/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
echo "== toolchains =="
$SH/sh-elf-gcc --version | head -1
$M68K/m68k-linux-gnu-as --version | head -1
echo "== gfx packed4 + sfx + ssf test =="
python3 tools/mkgfx.py
python3 tools/mksfx.py
python3 tools/mkssf_test.py
python3 tools/mkgfxlz.py
echo "== sndpack =="
python3 sndpack/pack.py > sndpack/pack.log
tail -2 sndpack/pack.log
echo "== SH-2 translated program (prog_exec.c, cart .rom) =="
SHC="-m2 -mb -fomit-frame-pointer -ffreestanding -nostdlib -Ish2 -Ibuild ${TEST4M:+-DSSF_TEST4M}"
[ -f $B/prog.o ] && [ $B/prog.o -nt "$PN/work/prog_exec.c" ] && [ $B/prog.o -nt sh2/rt.h ] && [ $B/prog.o -nt sh2/mem_sh2.h ] || $SH/sh-elf-gcc $SHC -Os -c "$PN/work/prog_exec.c" -o $B/prog.o 2> $B/prog.warn
echo "prog warnings: $(grep -c 'warning:' $B/prog.warn || true)"
echo "== SH-2 runtime + render + pwm =="
$SH/sh-elf-as --big --isa=sh2 -o $B/crt0.o sh2/crt0.s
for f in main render pwm; do
  $SH/sh-elf-gcc $SHC -O2 -Wall -c sh2/$f.c -o $B/$f.o 2> $B/$f.warn
  cat $B/$f.warn
done
$SH/sh-elf-gcc -m2 -mb -nostdlib -T sh2/sh2.ld -o $B/pang3_sh2.elf \
  $B/crt0.o $B/main.o $B/render.o $B/pwm.o $B/prog.o \
  -lgcc -Wl,-Map=$B/pang3_sh2.map
$SH/sh-elf-size -A $B/pang3_sh2.elf | tee $B/sizes-elf.txt
$SH/sh-elf-objcopy -O binary -j .vectors -j .text -j .rodata -j .data $B/pang3_sh2.elf $B/sh2.bin
$SH/sh-elf-objcopy -O binary -j .rom $B/pang3_sh2.elf $B/rom.bin
sym() { $SH/sh-elf-nm $B/pang3_sh2.elf | awk -v s=$1 '$3==s{print $1}'; }
BSS_END=$(sym __bss_end)
echo "lo .bss end 0x$BSS_END, limit 0x06008000, free $((0x06008000 - 0x$BSS_END)) B"
: > $B/syms.txt
for s in dbg_bad gfx_bad io_bad vcount lframes logic_on logic_missed_g \
         snd_count snd_last snd_drop render_count flip_count slot_used \
         slot_overflow snap_count snap_skip gfx_bad_code dirty_cells full_renders full_pal full_org prof_hash prof_dirty prof_draw prof_flip prof_wait dirty_s3 dirty_s2 dirty_s1 dirty_obj \
         ssf_switches ssf_test_ok ssf_test_bad ssf_timeout catchup_count ee_reads ee_writes pad_raw pad2_raw pad_in1 pad_in0 pad_coin_pulses pad_start_pulses pad_frames \
         pwm_trig pwm_busy_ignore pwm_sfx pwm_irqs pwm_underrun pwm_stop \
         pwm_q_drop pwm_voice_mask; do
  echo "$s=$(sym _$s)" >> $B/syms.txt
done
printf "C_pc=%08x\n" $((0x$(sym _C) + 0x64)) >> $B/syms.txt
cat $B/syms.txt
SH2_SIZE=$(stat -c %s $B/sh2.bin)
cat > $B/sh2syms.inc <<EOT
        .equ SH2_ROM_OFS, 0x8000
        .equ SH2_SIZE, $(( (SH2_SIZE+3)/4*4 ))
        .equ SH2_MSTART, 0x$(sym _master_start)
        .equ SH2_SSTART, 0x$(sym _slave_start)
        .equ SH2_MVBR, 0x$(sym _master_vbr)
        .equ SH2_SVBR, 0x$(sym _slave_vbr)
EOT
cat $B/sh2syms.inc
echo "== MD 68000 boot =="
$M68K/m68k-linux-gnu-as -m68000 --register-prefix-optional -I md -I $B -o $B/boot.o md/boot.s
$M68K/m68k-linux-gnu-ld -T md/md.ld -o $B/md.elf $B/boot.o
$M68K/m68k-linux-gnu-objcopy -O binary $B/md.elf $B/md.bin
ls -l $B/md.bin $B/sh2.bin $B/rom.bin
echo "== mkrom + verify =="
if [ -n "${TEST4M:-}" ]; then
  OUT=${OUT:-build/pang3_4mtest.32x}
  python3 tools/mkrom_test.py $B "$OUT"
else
  OUT=${OUT:-../pang332x_m4.32x}
  python3 tools/mkrom.py $B "$OUT"
  python3 tools/verify.py "$OUT"
fi
echo "BUILD_OK $OUT"
