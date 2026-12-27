# E06Y　关闭输出数据库与多视口释放

[操作实录](index.html) · [模拟输入](close.odb.mock.json) · [场副本](odb.e) · [生命周期记录](lifecycle.csv) · [记录核对程序](../../tests/verify_odb_close.py) · [定向测试和 MCP 回执](checks.txt)

依据 Abaqus/CAE 2025 [关闭输出数据库](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dbsviwcloseodb.htm)和[会话坐标系](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-m-ResCsys-sb.htm)。本轮在 macOS 使用模拟 odbAccess。程序以只读方式提取场数据后即关闭源文件句柄，直至用户关闭数据库前，保留已打开的场副本和会话状态。

## 视频对照

1. [打开与准备](index.html#E06Y-01)　通过文件 → 打开载入模拟双实例库 A。工具 → 坐标系 → 创建一个会话轴 Beam。在管理器中检查这个名称。
2. [多视口](index.html#E06Y-03)　连续执行两次视口 → 创建。视口 1～3 均显示 A。通过 MCP 桥接打开 B（MCP.odb），视口 3 选择 Load 步时间 0.5。另两个视口继续显示 A。
3. [查看与取消](index.html#E06Y-05)　文件 → 关闭 ODB。逐行检查库名、上次更新和引用视口，下方显示选中库的完整源路径。选 A，取消。三个视口和两个缓存都应保留。
4. [选择性关闭](index.html#E06Y-06)　再次选择 A 并确定。视口 1、2 保留窗口但清空显示。视口 3 仍为 B，时间和变量不变。检查结果选择器中 A 消失。切到空视口 1，再回到视口 3。
5. [关闭当前库](index.html#E06Y-08)　打开坐标系管理器，关闭 B，检查管理器随之关闭。此时三个视口均为空，场变量禁用，MCP 的总帧数和活动帧数均为 0，帧详情为空。没有打开的输出库时，关闭命令不可用。
6. [重开与未引用库](index.html#E06Y-09)　重新打开 A。会话坐标系为空，当前 ODB 中保留 Plate-45。再打开 B，关闭引用视口一列为空的 A，检查 B 仍能读取。
7. [MCP](index.html#E06Y-11)　回读 Load 步时间 0.5，检查作业列表和模型版本。交换面板内执行只读自测。未提交计算作业。

## 复核证据

在总包根目录执行 `python3 tests/verify_odb_close.py`，需安装 ncdump。程序对照模拟输入、场副本和 10 条记录，检查 4 次关闭窗口中的选择及引用视口、读取器数量、活动视口总帧数与帧详情是否存在。cacheA、cacheB 仅跟踪最初两个转换文件。重新打开会创建新的临时目录，旧文件标记应保持为 0。

本机 GUI 过滤词为 `cae_ui_e06_close_odb`，配套 CTest 为 `gmp_native_input`。巡览触发菜单动作、向列表和按钮发送 Qt 点击事件，第二个库由 MCP 桥接处理函数打开。巡览另用 VTK 弱引用检查旧读取器销毁，检查原临时目录消失、两个模拟输入内容不变。记录核对程序只检查归档数据，未在离线环境重新运行 GUI。

## 双端验收

使用两份带多步位移和已存直角坐标系的真实 ODB，在 Windows 目标程序及有许可的 Abaqus/CAE 上重复上述过程。Abaqus 端通过文件 → 打开选择 B。分别记录菜单位置、默认选中行、更新时间格式、取消焦点、空视口和会话轴状态。目标程序另需检查 MCP 及 Windows 下文件占用。真实 ODB、Windows、内存峰值、坐标系写回和双端一致性尚未验证。
