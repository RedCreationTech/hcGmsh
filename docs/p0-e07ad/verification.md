# E07AD · 让 AI 在当前工程绘制并拉伸狗骨头试样

[分段实录](index.html) · [绘制参数](dogbone.json) · [跨会话手册第 3 节](../MCP跨AI会话使用手册.md) · [测试回执](checks.txt)

## 从需求到实体

1. 打开同一版本的 GMP-ISE 与 MCP 服务，连接桌面桥，在工具菜单允许本机 MCP 编辑。用工程副本测试。核对 `cae_session_get` 返回的路径、模型、版本和权限。49 项工具中应有 `cae_sketch_draw` 与 `cae_part_extrude`。
2. 让 AI 用示例 JSON 的名称和图元，按手册补齐会话、工程、请求编号和预期版本。先设 `dry_run=true` 预检。预期有 12 个图元，1 个闭环，工程版本不变。预检只分析草图拓扑，实体可否生成还要经过几何内核检查。
3. 换请求编号，去掉预检标志。用前四条指令绘制六个图元，此时拉伸应失败，保留草图且不产生部件或特征。用返回的 `sketch_id` 续画后四条，确认闭环及零开口、零分支。也可一次提交全部八条指令。
4. 用同一草图编号调用 `cae_part_extrude`，设置 `name=Dogbone`、`depth=5`。回读部件及特征编号。模型树中应有一张草图、一个拉伸特征和一个三维实体部件。桌面保存重开，再双击草图，确认能接手编辑。结束后关闭 MCP 写权限。

## 验收依据

示例单位为毫米，总长 100，两端夹持段各长 20、宽 20，平行段长 50、宽 10，四段四分之一圆弧半径 5。两侧过渡区合计面积为 10 × 20 − 25π。实体理论体积为 (40 × 20 + 50 × 10 + 10 × 20 − 25π) × 5 ≈ 7107.300918 mm³。定向巡览从 BREP 文件读回体积，允许绝对误差 0.00001 mm³。尺寸仅为演示，实际制样需按客户图纸和试验标准确定。

独立的 `gmp_mcp` 进程通过标准输入输出连接测试专用桌面桥。测试在临时目录新建同名空白工程，限制子进程搜索路径，将其外部 Gmsh 程序路径指向不存在的文件。另查矩形带孔和样条预检、只读保护、无效图元整批拒绝、重复请求、过期版本、同名部件、关联后禁止追加，以及手工编辑时禁止写入。模型由程序调用原生绘图和拉伸逻辑生成，录像中的操作由固定用例驱动。

桌面端使用 OpenCASCADE 生成实体，仍需保留随软件分发的 Gmsh 库以生成预览网格和物理组。模板工具 `create_specimen_simulation` 另行生成几何脚本并调用外部 Gmsh 划网格。要在当前模型树继续编辑，请使用上面的草图流程。

对照 Abaqus/CAE 的[独立草图](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-skestandalone.htm)与[拉伸](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-prtconcextrude.htm)概念。本轮开放独立 XY 草图和基本实体拉伸。已有图元替换、约束编辑、面上加工和历史特征重建仍须在桌面操作。Windows 发行包与同版 Abaqus 双端验收待核。

## Windows 定向复测

在新构建解压目录中打开单独的 PowerShell 窗口。以下命令在临时目录测试，完成后关闭该窗口，避免后续启动沿用巡览变量。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'native_sketch_contract'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$p = Start-Process .\gmp_ise.exe -Wait -PassThru
$p.ExitCode
Get-ChildItem $env:GMP_SCREENSHOT_DIR
```

预期正常退出并输出临时工程和巡览截图。另按上方操作手工验收，检查模型树、视口、保存重开和人工编辑。若客户端仍列出 47 项，先核对两个程序的路径和版本，重启 MCP 连接并刷新工具清单。
