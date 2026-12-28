#!/bin/bash
set -e
export PS2DEV=${PS2DEV:-$PWD/ps2dev}
export PS2SDK=$PS2DEV/ps2sdk GSKIT=$PS2DEV/gsKit
export PATH=$PATH:$PS2DEV/bin:$PS2DEV/ee/bin:$PS2SDK/bin
bin2c $PS2SDK/iop/irx/audsrv.irx audsrv_irx.c audsrv_irx
mips64r5900el-ps2-elf-gcc -D_EE -G0 -O2 -I$PS2SDK/ee/include -I$PS2SDK/common/include -I$GSKIT/include \
  game.c audsrv_irx.c -o GAME.ELF -T$PS2SDK/ee/startup/linkfile \
  -L$PS2SDK/ee/lib -L$GSKIT/lib -lgskit -ldmakit -lpad -laudsrv -lpatches -lm
mkdir -p iso && cp GAME.ELF iso/
printf 'BOOT2 = cdrom0:\\GAME.ELF;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n' > iso/SYSTEM.CNF
genisoimage -l -allow-limited-size -V KOTAPS2 -o kota-ps2.iso iso
