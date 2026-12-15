# ROME3 三机并行实验

每台机器只运行一份分片。A 使用当前机器已有的 results/rome3_20261204_A 检查点，B 和 C 分别处理另外 106 个实例。请勿同时运行旧的全量命令。

## 安装与预检

本机验证环境为 Ubuntu 22.04 x86-64、Python 3.10、Open MPI 4。Ubuntu 22.04 可安装以下依赖。

```bash
sudo apt update
sudo apt install python3 util-linux openmpi-bin libopenmpi3 libgmp10 libgmpxx4ldbl libmpfr6 libstdc++6 zlib1g
```

**方式一，使用完整部署包。** 在 A 的 MC_BINS 下运行 bash rome3_3hosts/package.sh 可重新打包。将 rome3_workers.tar.gz 复制到 B、C，在各自的空目录下解压。压缩包包含求解器、检查脚本、编码器和输入，不包含任何已有结果或系统动态库。

```bash
tar -xzf rome3_workers.tar.gz
cd MC_BINS
python3 -B rome3_3hosts/check.py
```

**方式二，使用 Git。** 两仓库平级放置，KC_lab 必须命名为 MC_BINS。若远端尚无本次修改，将 A 的 rome3_3hosts.tar.gz 放到全新 MC_BINS 下，解压覆盖运行脚本。已有本地修改时先备份同名文件。

```bash
git clone git@github.com:loiufam/Algorithm_DXD.git Algorithm_DXD
git clone git@github.com:loiufam/KC_lab.git MC_BINS
cd MC_BINS
tar -xzf rome3_3hosts.tar.gz
python3 -B rome3_3hosts/check.py
```

Git 跟踪全部七个求解器和 flow_cutter_pace17，兼容机器优先直接运行。预检检查文件、动态库、350 个输入及分片，使用临时小矩阵实际并行跑 7 × 4 项，要求每次计数为 2，再检查断点跳过。成功时最后一行含 resume passed。不要用 root 启动 MPI。缺库先按 ldd 提示安装，MPI 需匹配 libmpi.so.40、libmpi_cxx.so.40，且至少支持 8 个本地 rank。若遇 Exec format error、非法指令或不兼容的 glibc，使用兼容系统或从相应上游源码重编译受影响的程序。微型测试无法验证大实例峰值内存、长时间稳定性或所有指令路径。

Algorithm_DXD 下原有的 python3 bin/check_experiment_setup.py --all-counters --memory-gb 32 也会检查七个求解器，但依赖 main、zdd_compiler、D3X 等文件。当前版本七求解器检查使用固定 8 GiB，参数只传给 d4 编码测试。仅部署本实验时使用上述独立预检即可。

## 启动、监控与续跑

在各自 MC_BINS 下只执行对应一行。建议在 tmux 内运行，断开 SSH 后可继续运行。添加 --dry-run 只显示参数与清单。若中断，重复同一命令即可自动加载已有 CSV。不要同时运行同一分片的两个副本。

```bash
bash rome3_3hosts/run.sh A
bash rome3_3hosts/run.sh B
bash rome3_3hosts/run.sh C
```

每次超时 1500 秒，8 个 MPI rank，每进程虚拟地址空间上限 32 GiB（prlimit --as）。多个 rank 和其他任务共享物理内存，整机总量可能超过 32 GiB。默认以 nproc 为逻辑 CPU 预算，普通任务计 1，MPI 任务计 8。同一实例的不同求解器和编码可同时运行。16 个逻辑 CPU 可同时跑两项 MPI，或一项 MPI 加八项普通任务。预算不是独占绑核。限制常见数学库线程为 1，关闭 Open MPI 默认绑核。若使用容器或共享主机，应按实际 CPU 配额和内存余量下调预算。例子如下。

```bash
CPU_SLOTS=12 python3 -B rome3_3hosts/check.py
CPU_SLOTS=12 bash rome3_3hosts/run.sh B
free -h
df -h /tmp .
```

预算最低 8。主机 MemAvailable 低于 4 GiB 会暂停派发，所有任务结束后仍不足则退出。检查无法防止已启动进程随后一起增长导致 OOM。/tmp 或结果盘剩余低于 1 GiB 时停止派发并退出。Open MPI 4 会话目录放入任务临时目录，正常结束和超时后由运行器回收。断电或强杀仍可能有残留。运行期间检查 CSV 的 error、memout、incomplete，续跑按已有键跳过，错误也不会自动重试。

## 合并和可比性

A 保留 885 条原 40 GiB、旧调度下的 timeout（run_id 为 20261204_111041），排除了四条异常 dmc 记录供重跑。新任务全部按 32 GiB 运行。新旧记录和不同硬件有可比性限制，做统一条件对比时需重新运行旧记录。各机保存 config.json 和 CPU、内存、系统版本信息供复核。原始目录 results/rome3_counters_20261204 保持不变。

将 B、C 的 results/rome3_20261204_B 和 results/rome3_20261204_C 整个目录复制到 A 的 MC_BINS/results 下，与 A 的分片平级。运行以下命令。

```bash
python3 -B rome3_3hosts/merge.py
```

合并检查 9800 个唯一组合及分片归属，输出至 results/rome3_20261204_merged，包含 runs.csv、mc_best.csv、mc_summary.csv。已有合并目录不会覆盖。完整性检查不代表每项均求解成功。

## dmc 间歇性计数异常

旧版在缺少独立的 s 行时会误用 Expression evaluation。这是中间值，在本预检中可以为 1，最终模型数应为 2。修订版使用 Open MPI 4 的 --tag-output 识别 0 号进程的最终 s 行，缺失或冲突时不再使用中间值。更新运行器不会改变已启动的 Python 进程，也不会重新计算原 CSV。

在 MC_BINS 下运行以下命令。第一条用带进程标记的输出验证四种编码，第二条用旧版输出方式对比，均只执行微型实例。

```bash
python3 -B rome3_3hosts/diagnose_dmc.py --repeat 5 --ranks 8 3
python3 -B rome3_3hosts/diagnose_dmc.py --untagged --repeat 5 --ranks 8
```

每次生成独立 dmc_probe_* 目录，保存原始日志、CNF 和 MPI 环境。parsed 是修订版读到的结果，legacy 是未加标记时模拟旧版解析的结果。若有 CHECK，检查对应日志中的最终 s 行。若 0 号进程明确给出的最终值就不等于 2，应暂停使用该配置，保留对应日志调查求解器和 MPI 环境。不要将间歇通过视为问题已解决。
