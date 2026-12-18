# DADAO-v5 代码审查：待修问题清单

- **审查基线**：`ea800173b48dc2c6b4092241227fd8837c467c8d`（master，2026-12-18）。目前没有任何修复代码。
- **行号**：组件代码以补丁形式入库，行号指 `.patch` 文件自身的行号，不是应用后源文件的行号。
- **编号**：沿用审查时的编号，不连续处是因为按处理优先级重排。

证据标记：

| 标记 | 含义 |
|---|---|
| 实测 | 在构建出的 QEMU / gem5 / DADAO Linux 上复现，附复现程序 |
| 局部复现 | 用桩、模型、算术或单独编译的源文件复现，没有端到端跑 |
| 核对 | 对照源码确认代码如此，后果未实测 |
| 推理 | 只来自读代码，动手前请先自己确认 |

## 1. 复现方法

前置：按 `sdd/flow/bootstrap_node.sh` 的步骤建好工具链，再执行 `make build-gem5 build-musl build-busybox`（分开调用）。

```bash
./run_user.sh   <DADAO-v5 根目录> [byval2 align prctl vacx rem lrsc]
./run_kernel.sh <DADAO-v5 根目录> [reread sigbus fork2 futexrw futexro futexcx]
```

输出含 `BUG` 即复现。`futexro` / `futexcx` 的复现现象是 `dadao: die`，且没有 `ALIVE`；`futexrw` 是可写页对照，应返回 0。
`align` 的偏移取决于入口 SP，个别组合会碰巧显示 OK；`prctl` 只看 QEMU，gem5 SE 没有实现该系统调用。

## 2. 第一批：已实测，优先修

### 内核

前缀 `kernel/linux/patches/arch/dadao/`。

**#7 [高] futex 没有异常表项，用户态可让内核停机**
- 位置：`include/asm/futex.h.patch:68,84`
- 原因：`lr.t` / `sc.t` 内联汇编没有 `__ex_table`。前面的 `get_user` 只验证可读，所以只读页上 `sc.t` 触发 NWPERM 后找不到修复入口，走到 `dadao_die`。
- 实测：对只读页做私有 `FUTEX_WAKE_OP` 或 `FUTEX_LOCK_PI`，内核 `die code=0xef`。测试以 root 运行，但该系统调用不需要特权。
- 修复：为两条指令加异常表项，失败返回 `-EFAULT`。

**#8 [高] 缺页计数不清零，正常进程被 SIGSEGV 杀死**
- 位置：`mm/fault.c.patch:96,552-554,922-943`
- 原因：`dadao_pf_streak` 是全局变量，不区分任务和 mm，缺页成功后也不清零。同一地址、同一类缺页连续第 5 次即判 `die-budget`。
- 实测：循环“读取 + `madvise(MADV_DONTNEED)`”，第 5 次合法读取收到 SIGSEGV。
- 修复：成功安装映射后清零，并改为按任务计数；或去掉该预算，依靠通用重试逻辑。

**#16 [高] 二次 fork 破坏父子隔离**
- 位置：`mm/fault.c.patch:1118-1129,1175-1179`
- 原因：`parent_cow_page()` 只比较新子进程的 PFN，没有检查该页是否仍被更早的子进程共享，就把父进程的 PTE 改回可写。
- 实测：父进程先把页设为只读并 fork 子 1，再改回可写并 fork 子 2，然后写入 77；子 1 读到 77，应为 1。
- 修复：恢复写权限前确认页为独占，或删掉这段恢复，交给通用 `do_wp_page()`。同一函数中 `pte_offset_kernel(pmd_off())` 没有检查空 pmd，请一并处理。

**#31 [中] SIGBUS / OOM 一律变成 SIGSEGV**
- 位置：`mm/fault.c.patch:805-807,1019-1023`
- 实测：读取文件映射中超出文件末尾的页，收到信号 11，应为 7（SIGBUS）。OOM 部分只做了代码核对。
- 修复：按 `VM_FAULT_SIGBUS` / `VM_FAULT_OOM` 等分别处理。

### 编译器与 musl

LLVM 前缀 `toolchain/llvm-project/patches/`。

**#1 [高] 大于 64 字节的聚合按值传参时没有副本**
- 位置：`llvm/lib/Target/DADAO/DADAOISelLowering.cpp.patch:1674-1697`；Clang 侧 `clang/lib/CodeGen/Targets/DADAO.cpp.patch:260-264`
- 依据：`sdd/spec/DADAO-21-ABI-应用程序二进制接口.md` 规定由 caller 在栈上分配临时空间。
- 实测：被调函数修改参数后，调用者的局部变量和全局变量都被改成 99；O0、O2 均复现。
- 修复：`LowerCall` 对 byval 参数在 `CALLSEQ_START` 之前建栈对象并复制，传副本地址。测试须让 callee 写入参数，现有 `m6_aggregate_arg.ll` 只读不写。

**#2 [高] 局部变量对齐大于 16 时没有真正对齐栈**
- 位置：`llvm/lib/Target/DADAO/DADAOFrameLowering.cpp.patch:100,401-441`
- 实测：`_Alignas(64)` 的局部数组，地址对 64 取余为 16、32 或 48。
- 修复：序言里对齐 SP，局部对象从 SP（有 VLA 时用基址寄存器）寻址，入参仍从 FP 寻址。短期至少显式报错。

**#28 [中高] `va_arg` 读 `_Complex` 整型出错**
- 位置：`clang/lib/CodeGen/Targets/DADAO.cpp.patch:146-156`，对照调用方 `:254-284`
- 实测：`_Complex int` 之后的参数错位；`_Complex long` 自身就读错（`3+4i` 读成 `2+3i`）。
- 修复：整型 complex 走通用聚合分支，`Slots=(Size+63)/64`，两槽时按偶槽配对。`_Complex long double` 也应单独核对，未实测。

**#3 [高] musl `prctl()` 读错寄存器组**
- 位置：`toolchain/musl/series` 缺少 `src/linux/prctl.c` 的补丁
- 实测：`PR_SET_NAME` / `PR_GET_NAME` 都返回 `Bad address`。原因分析是：上游用 `unsigned long` 读全部可变参数，而指针实参在 RB 组。
- 修复：按 `op` 区分指针和整数参数，做法可参照已有的 `fcntl` 补丁。

### gem5

前缀 `sim/gem5/patches/src/arch/dadao/`。

**#4 [高] `ftrem` / `forem` 在 |y|/2 < |x| < |y| 时结果错误**
- 位置：`exec/fp_soft.cc.patch:692-695`
- 实测：`rem(0.75,1)` 得 0.75，应为 -0.25；`rem(3,4)` 得 3，应为 -1。QEMU 正确。
- 修复：`cmp < 0` 时再比较 2|x| 与 |y|：不大于时返回 x；大于时返回 −sign(x)·(|y|−|x|)。补该区间的向量。

**#5 [高] 普通 store 不清除其它 hart 的 LR 保留**
- 位置：`inst.cc.patch:290,710,1280`
- 依据：`sdd/spec/SimRISC-12` 的保留机制；`sim/gem5/README.md` 也声明任何 hart 的 store 都会清除。
- 实测：A 执行 `lr`，B 普通写入同一地址，A 的 `sc` 仍成功并覆盖 B 的值。QEMU 正确。
- 修复：普通 store 的两条提交路径也调用 `invalidatePeerReservations()`。

### QEMU 构建

**#67 [中] GCC 14 上编译失败**
- 位置：`sim/qemu/patches/target/dadao/helper.c.patch:55-57`
- 原因：包含 `common-semi.h` 的条件是 `CONFIG_ARM_COMPATIBLE_SEMIHOSTING`，但文件没有先包含定义它的 `CONFIG_DEVICES`，`do_common_semihosting` 因此没有声明。GCC 14 默认按错误处理。
- 修复：在系统模式部分加 `#include CONFIG_DEVICES`。修好前可用 `CFLAGS=-Wno-error=implicit-function-declaration` 绕过。

## 3. 第二批：测试流程假绿

这批会让失败显示成通过，建议与第一批并行修。

| # | 级别 | 问题 | 位置 | 证据 | 修复 |
|---|---|---|---|---|---|
| 12 | 高 | 节点同步中途断线仍可能报 PASS | `sdd/flow/sync_node_artifacts.sh:156,168,216-223` | 局部复现 | 逐个 `wait` PID，加完成标记 |
| 13 | 高 | 包装进程收到 TERM 后释放锁，构建仍在写 | `sdd/flow/gate_lock.py:172,290-297`、`sdd/flow/writer_guard.py:1048-1060` | 局部复现 | 转发信号，等子进程树退出再释放 |
| 14 | 高 | 驱动崩溃时读到上一轮 JSON | `tdd/tools/longrace.py:252,863-884`、`tdd/tools/longrace_sched.py:1234-1244` | 局部复现 | 运行前清旧结果，校验运行标识 |
| 15 | 高 | 外层超时杀不到 QEMU，残留孤儿且报告为空 | `tdd/arch/common/platform.py:550`、`tdd/tools/run_group.py:193-238` | 局部复现 | 按会话清理，内层超时短于外层 |
| 42 | 中 | L2/L3/夜间批超时同样残留孤儿 | `tdd/tools/l2_run.py:75-91`、`tdd/tools/l3_run.py:1068-1083`、`tdd/tools/longrace.py:127-140` | 局部复现 | 与 #15 同一方案 |
| 43 | 中 | 汇总忽略非零退出码、泄漏和缺失分片 | `tdd/tools/l3_run.py:1508-1563`、`tdd/ee-system/merge_llvm_ts_shards.py:30-99` | 局部复现 | 缺片、非零退出码、泄漏一律判失败 |
| 44 | 中 | 跨平台比对可能读旧 JSON | `tdd/tools/parity/run_parity.py:328-379,442-457` | 局部复现 | 运行前清旧结果 |

## 4. 第三批：高 / 中高，未实测

先写能失败的测试，再修。

| # | 级别 | 问题 | 位置 | 证据 | 修复 |
|---|---|---|---|---|---|
| 6 | 高 | QEMU 的 64 KiB 地址缓存掩盖 8 KiB 小页缺失 | `sim/qemu/patches/target/dadao/helper.c.patch:1354` | 核对，是否触发依赖上游 | GPF 不全的页按 8 KiB 映射 |
| 9 | 高 | 缺页路径不检查 `pagefault_disabled()`，原子区内可能睡眠或死锁 | `kernel/linux/patches/arch/dadao/mm/fault.c.patch:669,906` | 核对，后果依赖上游 | 入口检查后转异常修复 |
| 10 | 高 | 块设备把非整扇区分段向下取整，O_DIRECT 可能静默读写错数据 | `kernel/linux/patches/arch/dadao/drivers/dadao_blk.c.patch:201,217,334` | 局部复现（算术） | `dma_alignment=sector_size-1`，拒绝非整扇区 |
| 11 | 高 | `escape` 后的中断补投脉冲没有锁存，挂起中断可能一直不投递 | `hdl/chipyard/patches/generators/dadao-gewu/src/main/scala/gewu/GewuFile.scala.patch:2457-2462,2630-2636` | 核对 | 锁存 `escapeKick` 和 `hartKickWrite`，引发本次进入的写不得再次置位 |
| 17 | 中高 | `VM_FAULT_NOPAGE` 被当成致命错误 | `kernel/linux/patches/arch/dadao/mm/fault.c.patch:809-814` | 核对，语义依赖上游 | 返回用户态重试 |
| 18 | 中高 | 带帧指针的函数在 SP 之下保存 `rb2`，违反“不采用 red zone” | `toolchain/llvm-project/patches/llvm/lib/Target/DADAO/DADAOFrameLowering.cpp.patch:418-426,462-468` | 核对 | 先减 SP 再保存；恢复时先读回再动 SP |
| 19 | 中高 | Wuming 在异步中断时仍启动 FP 除法/开方/求余，旧结果可能被后续指令取走 | `hdl/chipyard/patches/generators/dadao-wuming/src/main/scala/wuming/common/WumingCore.scala.patch:1410-1411` | 核对 | 补 `&& !gewu.io.intr.valid` |

## 5. 待裁定，先不要改

- **#21 [中] 浮点下溢标志（UF）口径**：`sdd/spec/SimRISC-07-浮点运算.md:84` 自相矛盾，括注“按目标格式舍入后再判”，同时引用 IEEE 754-2019 §7.5。IDL、gem5、RTL 按前者，QEMU 按后者。相关实现：`idl/tools/idl_fp.py:440-485`、`sim/gem5/patches/src/arch/dadao/exec/fp_soft.cc.patch:280-292`、`hdl/chipyard/patches/generators/dadao-wuming/src/main/scala/wuming/common/WumingFP.scala.patch:504-507`。审查建议按 IEEE。
- **#20 [中高] 线程共用返回地址栈（MemRAS）**：规范没有规定由谁为新线程分配。涉及 `kernel/linux/patches/arch/dadao/kernel/process.c.patch:276`、`toolchain/musl/patches/src/thread/dadao/clone.s.patch` 和两个模拟器。审查建议由 libc 随线程栈分配，内核设置 `ra0`。

## 6. 第四批：中

| # | 问题 | 位置 | 证据 | 修复 |
|---|---|---|---|---|
| 22 | QEMU 对 8 KiB SRAM/ROM 的同页越界访问可能不报 CFXMEM | `sim/qemu/patches/target/dadao/helper.c.patch:1354` | 推理 | 按区域大小映射；与 #6 一起修 |
| 23 | gem5 `cfx2rd` 出错时仍把目标寄存器写成 0 | `sim/gem5/patches/src/arch/dadao/inst.cc.patch:1831-1835`、`sim/gem5/patches/src/arch/dadao/node_cfx.cc.patch:2185` | 核对 | 出错返回 false，跳过写入 |
| 24 | 页表页在物理内存外时模拟器直接退出，规范要求 `PTWFAULT` + `PTWACCERR` | `sim/qemu/patches/target/dadao/helper.c.patch:1223-1235`、`sim/gem5/patches/src/arch/dadao/node_tlb.cc.patch:543-572` | QEMU 核对，gem5 推理 | 投递该异常 |
| 25 | 信号帧按物理下标保存 RA 组，应为逻辑序 | `sim/qemu/patches/linux-user/dadao/signal.c.patch:124,147`、`sim/gem5/patches/src/arch/dadao/se_workload.cc.patch:4468,4753` | 推理 | 按 RAS 基准换算 |
| 26 | gem5 的 TLB A/D 回写绕过 D-cache | `sim/gem5/patches/src/arch/dadao/node_cfx.cc.patch:1505-1518` | 推理 | 改用 `writePteOr` |
| 27 | local-exec 与 initial-exec 的 TLS 偏移算法不一致 | `toolchain/llvm-project/patches/llvm/lib/Target/DADAO/DADAOISelLowering.cpp.patch:2106-2129`、`toolchain/llvm-project/patches/lld/ELF/InputSection.cpp.patch:18` | 推理；简单程序未触发 | 先构造未对齐的 PT_TLS 确认 |
| 29 | 非平凡 C++ 类按值传参时没查 C++ ABI | `toolchain/llvm-project/patches/clang/lib/CodeGen/Targets/DADAO.cpp.patch:248-284` | 推理 | 加 `getRecordArgABI` 检查 |
| 30 | musl `a_cas` 比较失败时没有屏障 | `toolchain/musl/patches/arch/dadao/atomic_arch.h.patch:125` | 核对 | 返回前加 `a_barrier()` |
| 32 | 启动脚本与 gem5 配置对退出码 125 的处理冲突 | `userland/images/rootfs/boot.py:221-223`、`sim/gem5/patches/configs/dadao/fs.py.patch:549,565-574` | 推理 | 统一口径，不把失败改成 0 |
| 33 | PID 1 被信号杀死时退出码为 0 | `kernel/linux/patches/arch/dadao/kernel/early_console.c.patch:246-248` | 推理 | 编码信号值 |
| 34 | 内核测试套件跳过重建时不看源码和配置变化 | `kernel/tools/linux/suite/run_suite.py:214-230` | 推理 | 加输入指纹 |
| 35 | Wuming 访存没有截到低 48 位 | `hdl/chipyard/patches/generators/dadao-wuming/src/main/scala/wuming/common/WumingCore.scala.patch:1009,1055-1062` | 核对 | 截断后再比较窗口 |
| 36 | 清理脚本会删除仍在使用的私有树 | `sdd/flow/clean_stale_tmp.py:32-39,75-110` | 局部复现 | 识别活跃任务；git 失败时拒绝删除 |
| 37 | 补丁生成遇到改名会漏掉删除 | `sdd/flow/make_patch.py:155`、`sdd/flow/check_patch_tree.py:387` | 局部复现 | 加 `--no-renames` |
| 38 | QEMU 使用私有源码树时路径拼接错误 | `Makefile:543` | 局部复现 | 用 `$(abspath ...)` |
| 39 | 配置戳记不含源码路径，可能编旧树却报 PASS | `Makefile:454,458,535,543` | LLVM 局部复现，QEMU 推理 | 戳记加入源码路径 |
| 40 | 安装根参数写成祖先目录时整树删除 | `sdd/flow/private_install.py:367,427-428` | 局部复现 | 拒绝共享根的祖先目录 |
| 41 | 一台节点 scp 失败后放弃其余节点 | `sdd/flow/sync_node_repo.sh:129` | 局部复现 | 逐台记录并汇总 |

## 7. 第五批：低

| # | 问题 | 位置 | 证据 |
|---|---|---|---|
| 45 | QEMU `ret` 在弹栈前就写寄存器 | `sim/qemu/patches/target/dadao/insn_trans/trans_ctrl.c.inc.patch:341` | 推理 |
| 46 | QEMU 争用 PI 锁时 futex 字的字节序暂时颠倒 | `sim/qemu/patches/linux-user/syscall.c.patch:125-185` | 推理 |
| 47 | 返回大结构体后没把地址放回 `rb16` | `toolchain/llvm-project/patches/llvm/lib/Target/DADAO/DADAOISelLowering.cpp.patch:1331-1375` | 推理 |
| 48 | 128 位返回值配对、栈上 `float` 位置与 ABI 不符；改规范须先裁定 | `toolchain/llvm-project/patches/llvm/lib/Target/DADAO/DADAOISelLowering.cpp.patch:201-213,1674` | 推理 |
| 49 | 汇编器误拒负的 `.long` 差值 | `toolchain/llvm-project/patches/llvm/lib/Target/DADAO/MCTargetDesc/DADAOAsmBackend.cpp.patch:325` | 推理 |
| 50 | 终端收到 ^D 后持续 EOF | `kernel/linux/patches/arch/dadao/kernel/semihost_tty.c.patch:302,409` | 推理 |
| 51 | PTE 在权限检查前就进缓存 | `hdl/chipyard/patches/generators/dadao-gewu/src/main/scala/gewu/GewuWalker.scala.patch:378,420` | 推理 |
| 52 | Wuqing 联合刷新后可能留下旧指令行 | `hdl/chipyard/patches/generators/dadao-wuqing/src/main/scala/wuqing/WuqingCore.scala.patch:292-323` | 推理 |
| 53 | `--settle-probe` 吞掉 `--wait-exit` 等动作并返回 0 | `hdl/host/dadao_tsi_host.cc:1290-1300` | 核对 |
| 54 | cache 填充中途出错会破坏干净行 | `hdl/chipyard/patches/generators/dadao-gewu/src/main/scala/gewu/GewuCache.scala.patch:549-574` | 推理 |
| 55 | TLB 范围命令的地址回绕 | `hdl/chipyard/patches/generators/dadao-gewu/src/main/scala/gewu/GewuTlbCmd.scala.patch:118` | 推理 |
| 56 | `SYS_ELAPSED` 用宿主时钟，约 5.1 小时后回绕 | `hdl/chipyard/patches/generators/dadao-wuming/src/main/resources/wuming/csrc/WumingSemi.cc.patch:729` | 局部复现（算术） |
| 57 | `guest_sh` 在 fork 前不刷新输出，`\$` 仍会展开 | `tdd/tools/lib/guest_sh.c:482` | 局部复现 |
| 58 | 签名宏的 `br.nn` 应为 `br.n`，会误红 | `tdd/shared/asm/signature.inc:105` | 核对 |
| 59 | 报告写 cache-model 开启，实际关闭 | `tdd/arch/run_arch.py:513-523`、`tdd/arch/common/platform.py:308` | 推理 |
| 60 | 平台名拼错时静默少跑 | `tdd/ee-tiny/run_inst_tiny.py:309,478` | 局部复现 |
| 61 | 空成员集也报 PASS | `tdd/tools/longrace.py:1589-1612` | 局部复现 |
| 62 | prune 删掉 `refs/dadao/patched/*` 后不重建 | `sdd/flow/fetch.py:171`、`sdd/flow/sync_cache.py:257-263` | 推理 |
| 63 | 冷树首次 `install-host` 失败（`:=` 在解析期求值） | `Makefile:705` | 局部复现 |
| 64 | 写者告警恒出现 | `Makefile:147,169`、`sdd/flow/writer_guard.py:230-279` | 推理 |
| 65 | 编码校验没实现文档所说的字段覆盖检查；现有 263 条数据无误 | `sdd/tools/validate_encoding.py` | 局部复现 |
| 66 | 缺 Linux 源码时抛 Traceback | `sim/tools/qemu/check_syscall_abi.py:429` | 局部复现 |

## 8. 基线与未覆盖范围

- `make -k check` 只剩 `check-linux-toolchain` 失败。测试机没有宿主 clang，报告里的宿主对照行因此不同，不是这些问题造成的。
- 没跑 L2/L3 和内核 K0–K6 门控，没构建 RTL 仿真，所以所有 HDL 条目都没有仿真证据。
- 没有审查：gem5 `se_workload.cc` 的大部分系统调用（约 8000 行）、QEMU 机器模型后半、Wuming 浮点加/乘/转换、两核译码器、汇编器大部分和指令编码表、FPGA 构建脚本。

## 9. 与下一阶段计划的关系

下一阶段计划为：完整外设与 LLC、多核、超标量、向量与矩阵。建议先处理以下条目，否则问题会被放大，或更难定位。这里只是按问题性质做的归类，没有针对新设计验证。

| 方向 | 建议先处理 | 原因 |
|---|---|---|
| 完整外设 | #10、#11 | 块设备可能静默读写错数据；中断补投丢失会表现为 DMA 等待挂死 |
| LLC | #26、#52、#54 | 都是 cache 一致性或填充出错的问题，多一级缓存后更难定位 |
| 多核 | #5、#8、#9、#20、#30 | LR/SC 参考模型、全局缺页计数、原子区缺页、线程返回地址栈、CAS 失败路径的内存序 |
| 超标量 | #11、#19 | 中断补投，以及中断时已启动的长延迟运算要能取消 |
| 向量与矩阵 | #1、#2、#18、#21 | 大对象传参、大于 16 字节的栈对齐、栈指针之下的保存、浮点标志口径 |

无论走哪个方向，都建议先修第二批（#12–#15、#42–#44），否则新功能的测试结果不可信。
