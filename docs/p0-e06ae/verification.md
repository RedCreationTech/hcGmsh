# E06AE　从分文件模型读取节点方向

[分段实录](index.html) · [模拟库](deck.odb.mock.json) · [主输入](deck.inp) · [角度定义](axes/Angle.inp) · [原始副本](odb.e) · [改角后副本](edited.e) · [逐节点读数](fields.csv) · [复算程序](../../tests/verify_deck.py) · [自测记录](checks.txt)

## 如何核对

1. [打开与选择](index.html#E06AE-01)　文件 → 打开，以只读方式加载双实例模拟库，选择 Load 步 0.5 和符号 U1。结果 → 选项 → 变换 → 节点，提示 5 个输入文件、12 个局部节点。悬停可看文件列表。另 4 个节点使用全局方向。
2. [不改文件重开](index.html#E06AE-04)　通过 MCP 的 `open_odb` 重开。检查同一快照保留节点模式。两部件共用 `axes/Top Axis,Local.inp`。它在部件文件内按作业目录引用两次，用到的角度参数在后文定义。
3. [改角后重开](index.html#E06AE-05)　只在临时副本中把 `axes/Angle.inp` 的 90.0 改为 00.0，保留大小与修改时间。从文件菜单重开相同的库。新快照采用默认模式。再选“节点”，对照下表。两实例各有 2 个节点的方向发生变化。
4. [异常回退](index.html#E06AE-07)　依次让角度文件引用自身、引用不存在的 Absent.inp、使用不支持的函数。每次用 MCP 重开，检查提示和全部 16 个节点。不能保留先前的局部方向或只套用部分变换。
5. [修复与自测](index.html#E06AE-10)　恢复原文再重开，核对 90° 快照和节点模式。MCP 回读当前步帧、归档作业和模型版本，再从交换面板执行只读自测。模拟库未改写。

| 节点与初始位置 | 全局或异常回退 U1 | 90° 和恢复后 U1 | 0° 局部 U1 |
|---|---:|---:|---:|
| West-1 的 81，(0, 0, 1) | 0.10 | −0.05 | 0.10 |
| East-1 的 81，(2.3, 0, 1) | 0.20 | −0.20 | −0.10 |

解压后在总包或本轮附件根目录运行 `python3 tests/verify_deck.py`，需安装 ncdump。程序按几何位置和实例旋转独立推算局部轴，对比 8 个状态的 128 条位移、反力和节点张量 NT11 记录，另核对改角前后所有帧的原始场及快照复用情况。源码巡览过滤词为 `cae_ui_e06_deck`，配套 CTest 为 `gmp_native_input`。

## 手册依据和适用范围

- [结果变换](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm)中的节点模式采用预定义局部方向。这里沿用 E06AD 的集匹配方式。请使用与计算对应的同名 INP，名称相同无法证明版本相符。
- [INCLUDE](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-include.htm)和[输入语法](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMODRefMap/simamod-c-inputsyntax.htm)规定文件名与相对路径。这里假定 ODB 所在目录就是提交目录，只读取目录树内的 UTF-8 普通文件，不跟随链接，不支持加密输入。主文件计入最多 32 层、4096 次读取。
- [参数定义](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMODRefMap/simamod-c-parinput.htm)按出现顺序计算，变换坐标使用最终参数值。只替换单行六个坐标中的数值参数，支持基本四则、幂、pi、sin、cos、tan、sqrt、abs 和 exp。不会执行输入脚本。无法解析的参数即使不用于方向也会导致全局回退。
- 重开时对主文件和各引用文件按内容校验，旧快照仍可从已打开的库列表查看。ODB 文件本身仍按路径、大小和修改时间判定。这里使用模拟 odbAccess，示例 INP 不可直接求解。真实 ODB 内嵌节点四元数、其他参数语法、Windows 与 Abaqus 实机一致性尚待验证。
