#!/bin/bash
# 用法：run_kernel.sh <DADAO-v5 根目录> [用例...]；首次会增量构建 K6 镜像；在 QEMU Vast 上逐个启动
H=$(cd "$(dirname "$0")" && pwd); cd "$1" || exit 2; R=$PWD; shift
T=$R/.dadao/cross-toolchain/bin M=$R/.work/source/musl
B=$(find "$R/.dadao/cross-toolchain/lib/clang" -name libclang_rt.builtins.a | head -1)
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
$T/clang -target dadao-unknown-elf -nostdinc -I$M/obj/include -I$M/include -I$M/arch/dadao -I$M/arch/generic -O1 -std=gnu11 -w -c "$H/kpoc/kt.c" -o $O/kt.o && $T/ld.lld -o $O/kt $M/lib/crt1.o $O/kt.o --start-group $M/lib/libc.a $B --end-group || exit 1
python3 kernel/tools/linux/boot_busybox.py --build --command 'exit 0' > $O/base.log 2>&1 || { tail -20 $O/base.log; exit 1; }
python3 "$H/kpoc/mk.py" "$(find .work/ -name initramfs.cpio | head -1)" $O/kt $O/all.cpio || exit 1
for t in ${*:-reread sigbus fork2 futexrw futexro futexcx}; do echo "== $t"
 timeout 120 python3 kernel/tools/linux/boot_busybox.py --initrd $O/all.cpio --command "/kt $t; echo ALIVE; exit 0" > $O/$t.log 2>&1; echo "boot rc=$?"
 grep -a "^$t: \|^ALIVE\|unserved PTW\|unrecoverable\|dadao: die" $O/$t.log | cut -c1-160; done
