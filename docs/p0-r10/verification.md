# R10 分析步、载荷、边界条件、接触及约束验收

2026-12-24 · 客户 §9～10 · TASK-018、019、025 · [剩余任务](../CAE交互改造剩余任务清单.md)

**本机两项定向巡览及 MCP 回归通过。** 本批验证了界面操作、工程保存重开、生成的 MOOSE 输入片段和不支持项的拦截。未执行求解，未做同语言 Abaqus/CAE 实机逐控件对照。客户签收待定。

[本地演示视频](cae-ui-tour.mp4)按仓库约定忽略。拿到视频后放在本文同目录，点击下表时间，或在播放器按秒定位。远端可查看[生成输入摘录](input-blocks.md)和关键帧。

[增量检查](increment.jpg) · [幅值](amplitude.jpg) · [体力](load.jpg) · [历史请求](history.jpg) · [状态矩阵](matrix.jpg) · [删除迁移](rebind.jpg) · [接触属性](pair.jpg) · [主面](primary.jpg) · [从面](secondary.jpg) · [间隙搜索](gap.jpg) · [内嵌检查](host.jpg) · [MCP](mcp.jpg)

## 复查顺序与手册依据

| Abaqus/CAE 2025 参考 | 本机操作 | 验收观察点 |
|---|---|---|
| [创建分析步](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-simstepmancreatebtn.htm) | 分析步 → 创建，命名 Loading，插入到 Initial 后。选通用 → 静力，通用 → 继续，编辑基本、增量、其他 | 选未映射的扰动过程应提示原因。设置周期 2、初始 0.1、最小 0.2，应定位到冲突字段。改最小 0.001、最大 0.5、最大迭代 32 后保存 |
| [表格幅值](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-amptabular.htm) | 载荷模块 → 幅值 → 创建，选表格，继续。加入第三行，先重复时间 1，再改为 2 | 重复时间不能通过。Ramp 的时间为 0、1、2，幅值为 0、1、0.5 |
| [边界创建](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-lbihelptopicscreatebc.htm)与[管理器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-lbieditmanager.htm) | 选分析步、类别、类型并继续。视口左键选择体组，中键完成，或从列表选区域。编辑变量、大小、幅值并确认 | Weight 作用于 concrete，大小 12，引用 Ramp。Initial 左端固支，Loading 右端位移为 Ramp 的 2 倍，另对 ysym 施加 3.5 的全分量压力 |
| [创建输出请求](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-simodbcreatebtn.htm)与[场输出编辑器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-simodbeditorfield.htm) | 在分析步模块分别创建场和历史请求，选步后继续，指定区域、变量和频率 | 两个场请求间隔 0.25 和 0.5 时，输入生成返回冲突。统一到 0.25 后同时包含 DamageC、DamageT。右端反力与左端平均位移不可串区 |
| [面面接触](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itnhelpsurftosurfstd.htm) | 相互作用 → 创建，选择主面、从面。编辑时交换，重选，切换接触属性与区域检查 | 同面被拒绝，主面红色、从面品红色。编辑取消保留上次确认值。无摩擦输入应移除摩擦系数 |
| [绑定](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itnhelptied.htm)与[内嵌区域](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itnhelptopicembedded.htm) | 约束 → 创建。绑定时选择主从面和位置容差。内嵌时先选钢筋线组，再选宿主 | 绑定和内嵌均可保存并重开。未抑制时提示该约束没有求解映射。抑制后对应拦截解除 |

## 本批录像索引

本机录制 155.45 秒，共 3109 帧，1368 × 804，20 fps。按字幕变更帧核对时间。时间从本批 MP4 的零秒算起，和旧总片分开计时。

| 编号 | 起止秒数 | 操作与检查 |
|---|---|---|
| R10-01 | [0.00–4.80](cae-ui-tour.mp4#t=0.00,4.80) | 分析步管理器，从 Initial 创建通用静力步 |
| R10-02 | [4.80–11.60](cae-ui-tour.mp4#t=4.80,11.60) | 自动增量，定位最小增量冲突，修改后检查迭代参数 |
| R10-03 | [11.60–17.55](cae-ui-tour.mp4#t=11.60,17.55) | 创建表格幅值，检查重复时间，输入三组线性插值数据 |
| R10-04 | [17.55–23.90](cae-ui-tour.mp4#t=17.55,23.90) | 创建体力，选择实体区域，大小设为 12 并绑定 Ramp |
| R10-05 | [23.90–30.20](cae-ui-tour.mp4#t=23.90,30.20) | Initial 创建左端固支，确认三个实体位移分量传递 |
| R10-06 | [30.20–37.30](cae-ui-tour.mp4#t=30.20,37.30) | 右端位移指定相对幅值，检查原曲线与缩放曲线 |
| R10-07 | [37.30–44.00](cae-ui-tour.mp4#t=37.30,44.00) | 创建全分量面压力，重新选择边界并复查载荷表 |
| R10-08 | [44.00–49.10](cae-ui-tour.mp4#t=44.00,49.10) | 场输出选择体区域，按每 0.25 时间单位请求材料变量 |
| R10-09 | [49.10–56.05](cae-ui-tour.mp4#t=49.10,56.05) | 第二个场请求检查间隔冲突，统一间隔后复核两个变量 |
| R10-10 | [56.05–64.55](cae-ui-tour.mp4#t=56.05,64.55) | 独立创建右端反力和左端平均位移历史请求，核对两个区域 |
| R10-11 | [64.55–68.30](cae-ui-tour.mp4#t=64.55,68.30) | 复制为 Holding，检查多活动步提交限制 |
| R10-12 | [68.30–77.90](cae-ui-tour.mp4#t=68.30,77.90) | 只在 Holding 把体力改为 24，取消幅值，核对原始步不变 |
| R10-13 | [77.90–81.85](cae-ui-tour.mp4#t=77.90,81.85) | 停用并恢复当前步体力，再恢复传递，检查生成输入 |
| R10-14 | [81.85–89.10](cae-ui-tour.mp4#t=81.85,89.10) | 按稳定标识上移与下移，取消删除，再确认迁移到 Holding |
| R10-15 | [89.10–92.90](cae-ui-tour.mp4#t=89.10,92.90) | 保存并重开，复核步标识、幅值、输出区域与状态格 |
| R10-16 | [92.90–96.70](cae-ui-tour.mp4#t=92.90,96.70) | 启动独立 MCP 进程，核对工具、会话、对象和版本 |
| R10-17 | [96.70–99.90](cae-ui-tour.mp4#t=96.70,99.90) | 隔离授权自测，预检、幂等回放、过期版本拒绝及撤权回读 |
| R10-18 | [99.90–104.70](cae-ui-tour.mp4#t=99.90,104.70) | 相互作用管理器，检查通用接触限制并创建面面接触 |
| R10-19 | [104.70–109.20](cae-ui-tour.mp4#t=104.70,109.20) | 选择主面和从面，拒绝同面后重新指定 |
| R10-20 | [109.20–111.20](cae-ui-tour.mp4#t=109.20,111.20) | 搜索间隙，从 0.1 放宽至 0.25，定位相距 0.2 的从面 |
| R10-21 | [111.20–120.30](cae-ui-tour.mp4#t=111.20,120.30) | 交换主从面后复原，校验摩擦系数、罚刚度及切向容差 |
| R10-22 | [120.30–127.50](cae-ui-tour.mp4#t=120.30,127.50) | 编辑接触，取消交换，再切换无摩擦并回读输入 |
| R10-23 | [127.50–136.10](cae-ui-tour.mp4#t=127.50,136.10) | 约束管理器中检查未映射类型，创建绑定并指定位置容差 |
| R10-24 | [136.10–141.70](cae-ui-tour.mp4#t=136.10,141.70) | 抑制绑定解除阻断，先选内嵌线，再指定实体宿主 |
| R10-25 | [141.70–145.50](cae-ui-tour.mp4#t=141.70,145.50) | 检查宿主外节点，重选内部钢筋并核对距离 |
| R10-26 | [145.50–149.80](cae-ui-tour.mp4#t=145.50,149.80) | 重开模型，核对约束引用与阻断，抑制后复查接触输入 |
| R10-27 | [149.80–155.45](cae-ui-tour.mp4#t=149.80,155.45) | 启动独立 MCP 进程，核对工具、会话、对象和版本 |

视频 SHA-256 为 `630f16cd38c282e03d29e7fa825c69102c00f75b69c618602297bfd79a8a11ab`。

## 回读与异常检查

1. **跨步修改**　复制 Loading 为 Holding。两个活动步同时存在时输入检查报错。在 Holding 的体力状态格中设大小 24 并改为恒定，确认 Loading 仍为 12。此时把 Holding 移到 Loading 前面应被拒绝。抑制 Loading 后只投影 Holding，输入中体力为 24，且不再引用 Ramp。
2. **传递与迁移**　停用 Weight 后输入不含该项。恢复回到 24，恢复传递回到 12。试上移和下移，先取消删除，再将 Loading 的创建引用迁移至 Holding。目标步已有冲突修改时须先恢复传递。重开后检查体力状态为已创建，表格幅值、位移缩放、边界与两组历史请求仍有效。
3. **接触参数**　两块实体相距 0.2，主面为 Main，外表面为 Outer，从面为 Secondary。搜索距离 0.1 无匹配，0.25 找到 Secondary。负摩擦系数、零罚刚度和小滑移均被拒绝。确认库仑摩擦 0.28、罚刚度 1e8、切向容差 0.002，核对生成的 Contact 块。取消交换后输入保持原值。改为无摩擦，生成块中不再有摩擦系数。
4. **绑定和内嵌**　Bond 使用位置容差 0.21，输入生成及提交前模型检查均应提示阻断。抑制后继续建 SteelBar。Host 为 30 × 20 × 10 实体，Outside 的两个节点高度为 12，Rebar 的两个节点高度为 5。先验证外部节点，再重选内部钢筋，核对宿主距离提示。保存重开后 Host 与 Rebar 不变，抑制 SteelBar 后仅保留可映射的接触块。
5. **MCP**　两个工程分别在重开后启动独立的 gmp_mcp 标准输入输出进程。握手、工具清单、会话、对象和版本均一致。分析工程 11 个对象、版本 20，接触工程 4 个对象、版本 6。分析工程还通过原生 RPC 核对未授权拒绝、授权预检、创建临时材料、同请求回放、过期版本拒绝、删除、撤权及对象列表恢复。未新增外部写权限。

## 对标差距

- 本批用 MOOSE 的 Transient 和时间增量表达准静态过程，需匹配的 QuasiStatic 物理场。管理器可以定义多步及传递状态，单执行器每次只执行一个活动步。未执行多步连续求解。静力扰动、频率提取、显式、热传导专用过程及热力耦合等尚无完整映射。
- 选择基于网格物理组。三维实体固支展开为三个零位移边界。仅验证了列出的载荷与边界组合，转角、反对称、集中力、重力、力矩和离心载荷等仍待补。表格幅值支持从零开始的步时间，解析表达式的位移幅值限单位缩放。
- 同一 Exodus 的场请求共用时间间隔，区域限制用于附加材料变量。历史请求按每个增量输出。RF 需要残差变量，损伤需要相应材料属性。输入摘录用于核对生成逻辑，未验证实际反力、位移、能量和场结果。
- 邻近面搜索计算从面节点到主面单元的最近距离，宿主检查取内嵌节点到宿主单元的最大距离。仅用简单网格检查了数值和选择，不保证识别任意相交面、穿透和法向。接触以实际应用档案支持为准。绑定和内嵌只保存定义，一般接触、小滑移、耦合、刚体、连接器和方程约束待接入。
- 巡览采集 Qt 主窗口和对话框。按钮、表格和视口使用鼠标事件，部分选项、数值、夹具与重开由测试程序设置。未运行全量巡检、Windows 打包或外部客户端写入测试。布局、焦点、全部快捷键与 Abaqus 同语言实机对照待做。

## 定向复现

在仓库根目录顺序执行。巡览驱动前台窗口，录制时避免向窗口输入。去掉 `GMP_PART_RECORD=1` 可跳过录制。编码需要 FFmpeg 和可用中文字体。

```bash
set -e
cmake --build build -j4 --target gmp_ise gmp_mcp
out=$(mktemp -d /tmp/gmp-r10.XXXXXX)
for step in cae_ui_r10_analysis cae_ui_r10_contact
do
  QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM=1 GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER="$step" GMP_PART_RECORD=1 \
    GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise >"$out/$step.log" 2>&1
  grep "$step PASS" "$out/$step.log"
done
python3 tools/encode_part_ui_tour.py "$out" --batch R10 --output "$out/cae-ui-tour.mp4"
```

同语言实机版本、比对日期、客户签收人和结论均待填写。
