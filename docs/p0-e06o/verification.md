# E06O　只读打开输出数据库

[操作录像](index.html) · [定向回执](checks.txt) · [模拟输入](demo.odb.mock.json) · [临时场副本](odb.e) · [视口读数](odb.csv)

本机使用模拟 odbAccess 接口。实录经过文件对话框、独立读取进程、真实 VTK 视口和 MCP 桥接。没有调用 Abaqus，也没有验证真实二进制 ODB。模拟输入是 JSON，仅供定向测试，不能作为真实 ODB 使用。

## 实机验收

1. 选择本机 Abaqus Python 3 能读取的真实小型输出数据库。建议使用两个 C3D8R 实例，节点和单元编号在各自实例中重复，两个时间步均输出全域节点位移和温度。先在 Abaqus/CAE [文件 → 打开](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-dbsmdbopen.htm) 中只读打开，记录文件哈希、实例、步数、帧数和两个实例各自的温度与位移极值。关闭后再在本程序复测。
2. 让启动程序 abaqus 在 PATH 中可用，或在启动本程序前设置 GMP_ABAQUS_COMMAND。Windows PowerShell 示例为 `$env:GMP_ABAQUS_COMMAND = 'C:\SIMULIA\Commands\abaqus.bat'`，请按实际安装位置调整。变量只填启动程序绝对路径，无需传参数。
3. 文件 → 打开 → 输出数据库，选择 .odb，确认只读。程序用本机 Abaqus Python 只读提取到临时 Exodus，在结果面板显示实例数、帧数、共同场和跳过的场。关闭结果面板后，当前视口仍保留。不会在模型中新增可编辑作业。
4. 选择主变量，查看变形。进入结果 → 步 / 帧，逐步核对[步内帧坐标](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKERRefMap/simaker-c-odbframepyc.htm)和场值。同一总时间的相邻步末帧、首帧各自保留。需要严格递增时间轴时，先到活动步 / 帧勾选取消选择重复的首帧，更新选择并应用。
5. 再次打开另一份较大结果，中途取消。核对原视口、活动帧、模型作业和源文件哈希。缺少启动器、版本不兼容或不支持的数据应提示失败。记录 Abaqus 与本程序版本、错误原文、场类别与差异，补入双端验收第 80 项。

## 模拟接口复核

加载和卸载各三帧。两个实例各有八个节点和一个单元。第 2、3 帧同为总时间 1，最高温度应为 322、338。取消重复首帧后，保留原始帧 0、1、2、4、5。损坏样例缺一个温度读数，读取应失败。未覆盖所有帧的 PARTIAL 不进入变量列表。

在仓库或总包解压根目录运行 `python3 -B tests/verify_odb.py`，需安装 ncdump。脚本从场副本独立读取 96 组节点温度与位移、12 个单元压力并核对 CSV。存储键 0 到 5 仅用于索引，单独打开 .e 不携带原始步时间。源代码定向巡览名为 cae_ui_e06_odb。

## MCP 操作

在已连接 GUI 的会话中调用 control_gui_viewport，传入本机真实路径。以下路径和场名需替换。

```json
{"odb_file":"D:/CAE/two-steps.odb","array":"TEMP","time_step":3}
```

核对 odb.read_only 和 viewport.frame_details 的 step、local_frame、step_time、total_time。录像中复用已筛选的数据库时，原始帧 3 顺延到 4，卸载步内时间 0.25，总时间 1.25。打开另一份未筛选副本时，原始帧 3 为卸载首帧，总时间 1。两次都不提交求解。

## 当前边界

只读模式固定开启。依赖兼容的本机 Abaqus 安装。仅提取全部帧共有、分量一致、覆盖完整的节点场或单元形心场。依据 [FieldValue](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKERRefMap/simaker-c-fieldvaluepyc.htm) 区分精度和复数分量。积分点值通过 [FieldOutput.getSubset](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKERRefMap/simaker-c-fieldoutputpyc.htm) 只读外推至形心。截面多值、共同场缺失空间读数、同一步内重复时间、不支持的单元或步类型会中止读取。暂不支持改写、版本升级或原生 Riks 数据导入。模态、频率、复数、更多单元、Windows 启动器、超大文件及真实 ODB 均需实机核对。
