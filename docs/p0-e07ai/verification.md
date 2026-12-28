# E07AI 多体加工与体域重建

[十二步实录](index.html) · [参数文件](cells.json) · [测试回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

## 为什么逐体核对

一个部件由左环和右盘组成。左环有中心孔，两侧各自有独立的物理组名。把中心孔从左移到右，总体积不变，但两侧的材料区域已经不同。验收时应检查顶面所属组、每个实体的体积、两个加工特征记录的目标和保存重开后的编号。

按 [Abaqus/CAE 拉伸切削](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtcutextrudebtn.htm) 与[重新生成特征](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsregenbtn.htm) 对照面、草图、方向、终止条件和上游编辑后的结果。体域名和 MCP 回执属于 GMP-ISE。以下两个归属异常用例检查本程序的保护行为，另行记录 Abaqus 实机在相同编辑下的处理。

## 复测步骤

用工程副本启用本机编辑。所有长度均为 mm。设 L 为左环顶面返回的组名，R 为右盘顶面返回的组名。两个名称由运行时生成，不能照抄字母。初始原点取两圆心的中点，顶面 Z=10，两次加工均指定部件坐标原点 (0,0,10)，局部轴与全局 X、Y 一致。

| 跳转 | 操作 | 核对 |
|---|---|---|
| [01](index.html#E07AI-01) | 用 base 画三个圆 | 左侧 (−30,0) 同心 R20 和 R4，右侧 (30,0) R16，共三个闭环 |
| [02](index.html#E07AI-02) | 用 extrude 沿正 Z 拉伸 10，查顶面 | 只有两个实体。顶面积分别为 384π 和 256π |
| [03](index.html#E07AI-03) | 对 left 依次省略目标、选 L 两次、只选 R | 三次均拒绝，工程版本、对象、预览及文件不变 |
| [04](index.html#E07AI-04) | 取左顶面，用 left 只选 L，在 (−20,0) 切 R3 通孔 | 只从左环移走 90π mm³ |
| [05](index.html#E07AI-05) | 取右顶面，按 R、L 顺序预演 both | 两个盲孔半径分别为 5 和 2，深 3。回执按组名核对，工程不变 |
| [06](index.html#E07AI-06) | 提交双盲孔 | 左环再减 12π，右盘减 75π。加工目标顺序保持 R、L |
| [07](index.html#E07AI-07) | 用 transfer 预演将中心孔移至右盘中心 | 两个实体总数不变，内孔归属变化。失败指向基础拉伸 |
| [08](index.html#E07AI-08) | 用 detach 把中心孔移到两体之间 | 会产生第三个实体，应撤销并保留原历史 |
| [09](index.html#E07AI-09) | 用 resize 预演左右外半径变为 23 和 13 | 两个体域、三个特征，原版工程保持不变 |
| [10](index.html#E07AI-10) | 提交半径更改，按顺序检查三个特征 | 两个实体对应的原物理组名和两次切削的目标不变 |
| [11](index.html#E07AI-11) | 保存重开，刷新会话与写权限 | 按原部件和特征编号核对顶面归属、实体体积与网格文件 |
| [12](index.html#E07AI-12) | 在第 04 步返回的草图上用 bore 把 R3 改为 R4 | 左环再减 70π，右盘不变，后继双盲孔仍在 |

## 体积对照

下表单位为 π mm³。MCP 返回的数值以 mm³ 为单位，需将表中系数乘以 π。测试独立读取 BREP，按实体重心所在的左右侧识别两个体，再按组名核对接口数值。

| 阶段 | L | R | 总计 |
|---|---:|---:|---:|
| 基础体 | 3840 | 2560 | 6400 |
| 贯穿孔 | 3750 | 2560 | 6310 |
| 双盲孔 | 3738 | 2485 | 6223 |
| 改外径及重开 | 5028 | 1615 | 6643 |
| 扩大贯穿孔 | 4958 | 1615 | 6573 |

本例覆盖独立的平面多轮廓实体拉伸、内孔和后继切削。未验证旋转或扫掠多实体、装配引用、跨体合并或分裂后的材料迁移。Windows 和 Abaqus 双端实机对照见 E01 第 154 项。

## 重跑本例

macOS 开发机可在项目根目录定向运行。窗口巡览从独立的空白工程开始，启动同目录的 MCP 客户端。测试进程隔离外部 gmsh 命令，使用桌面安装所带的库。

```bash
ctest --test-dir build -R '^gmp_native_session$' --output-on-failure
GMP_SCREENSHOT_DIR="$(mktemp -d)" GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_multi_cell_contract ./build/gmp_ise
```

Windows 使用同一版本的两个 EXE，在解压副本目录启动 PowerShell。先退出正在编辑真实工程的桌面窗口，避免混淆。自动巡览通过只证明这一组输入在该包上通过，双端交互仍需单独对照。

```powershell
$folder = Join-Path $env:TEMP ("GMP-E07AI-" + [guid]::NewGuid())
New-Item -ItemType Directory -Path $folder | Out-Null
$env:GMP_SCREENSHOT_DIR = $folder
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'native_multi_cell_contract'
try {
    Start-Process -FilePath .\gmp_ise.exe -Wait -RedirectStandardError (Join-Path $folder 'tour.log')
    Select-String -Path (Join-Path $folder 'tour.log') -Pattern 'native_multi_cell_contract PASS','E07AI PASS'
    Write-Output $folder
} finally {
    Remove-Item Env:GMP_TOUR_STEP_FILTER,Env:GMP_TOUR_REAL_CLICKS,Env:GMP_SCREENSHOT_DIR -ErrorAction SilentlyContinue
}
```

若 Windows GUI 发行版没有标准错误输出，请手动按表复测并保存截图。只有截图而无回执时，逐体数值仍需从接口回读。
