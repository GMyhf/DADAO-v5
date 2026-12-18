#!/bin/bash
# 用法：run_user.sh <DADAO-v5 根目录> [用例...]；需先完成 install-host、build-musl、build-gem5
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$1" && pwd) || exit 2; shift
T=$R/.dadao/cross-toolchain/bin M=$R/.work/source/musl G=$R/.work/source/gem5
B=$(find "$R/.dadao/cross-toolchain/lib/clang" -name libclang_rt.builtins.a | head -1)
I="-nostdinc -I$M/obj/include -I$M/include -I$M/arch/dadao -I$M/arch/generic"
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
for o in O0 O2; do for c in ${*:-byval byval2 align prctl vacx tls rem lrsc}; do
 e=$O/$c-$o.elf; x=; if [ $c = rem ]; then $T/llc -filetype=obj "$H/poc/remx.ll" -o $O/remx.o || continue; x=$O/remx.o; fi
 $T/clang -target dadao-unknown-elf $I -$o -std=gnu11 -c "$H/poc/$c.c" -o $O/$c.o && $T/ld.lld -o $e $M/lib/crt1.o $O/$c.o $x --start-group $M/lib/libc.a $B --end-group || { echo "[$o $c] 编译失败"; continue; }
 echo "[$o $c qemu]"; timeout 20 $T/qemu-dadao $e
 echo "[$o $c gem5]"; (cd $O; timeout 300 $G/build/DADAO/gem5.opt -d $O/m5 $G/configs/dadao/se.py --binary $e 2>&1 | grep -a "OK\|BUG\|fatal\|panic" | head -8)
done; done
