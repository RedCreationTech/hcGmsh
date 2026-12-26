# R22 分析步、载荷、接触与约束验收

2026-12-26 · 客户 §9～10 · TASK-018、019 · [开发清单](../CAE下一阶段Abaqus交互优化清单.md) · [剩余任务](../CAE交互改造剩余任务清单.md) · [输入摘录](input-blocks.md) · [测试记录](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

本批在 macOS 上验证，步骤从网格已加载的分析步和相互作用模块开始。巡览使用 Qt 鼠标事件操作按钮、表格、视口与中键，部分输入框、下拉框与标签页由测试代码设值。录像仅留本机，同目录的关键帧和输入摘录可在仓库中复核。未运行求解器，尚无本批真实计算结果，也未做 Windows 与 Abaqus/CAE 同版本逐屏对照。

## 能力边界

| 项目 | 可定义 | 生成输入的范围 | 实算情况 |
|---|---|---|---|
| Loading 与 Holding | 可复制、换序、抑制、修改和恢复传递 | 可逐步预览。提交仅允许一个活动分析步 | 未验证连续求解与步间状态传递 |
| 瞬态热传导 | 可设周期、增量、容差 | 生成 Transient 执行器。温度变量、热容和热传导物理项需另行配置 | 未实算 |
| 体力、压力、重力、位移及固支 | 可选择区域和分量 | 重力按一个位移分量生成 Gravity，模型须提供密度和一致单位 | 未实算 |
| 场、历史请求 | 可编辑变量、频率及区域 | 回读 Exodus、Times、CSV 和后处理输入 | 未核对结果文件中的真实变量值 |
| 有限滑移面面接触 | 可选面、交换、搜索、修改属性 | 可生成现有 Contact 输入 | 未验证求解与接触响应 |
| 通用接触、小滑移、绑定、内嵌 | 可保存定义、编辑和抑制 | 活动时阻断，不转成有限滑移或其他近似约束 | 无求解映射 |

## A　分析步与载荷

1. 按[创建分析步](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-simstepmancreatebtn.htm)从 Initial 创建 Loading，静力通用，周期 2、初始增量 0.1。最小增量为 0.2 时必须拒绝。改为 0.001，最大增量 0.5，最大迭代次数 32。
2. 建立[表格幅值](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-amptabular.htm) Ramp，时间为 0、1、2，幅值为 0、1、0.5。体力 Weight 选 concrete，中键完成，大小 12，引用 Ramp。左端固支，右端位移取两倍 Ramp，ysym 面施加 3.5 的压力。
3. 在[场输出编辑器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-simodbeditorfield.htm)分别配置 DamageC 和 DamageT。统一到间隔 0.25 后检查材料变量。将其中一个请求改为每个增量，输入须提示频率混用。两个请求都改后，检查 Exodus 不再生成同步时间限制。恢复相同间隔，复核右侧反力和左侧平均位移分区。
4. 复制 Loading 为 Holding。按[管理器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-lbieditmanager.htm)选择 Weight 的 Holding 状态格，仅改该步为 24，取消幅值。先试将 Holding 提前，检查创建步顺序冲突。打开“逐步输入预览”，分别核对 12 与 Ramp、24 与恒定值。切换“输出请求”，核对材料变量、反力和平均位移。返回时工程版本不变。
5. 抑制 Loading，停用 Holding 中的体力，恢复后仍为 24。点“恢复传递”应回到 12。再上移和下移，删除 Loading 时先取消，再将引用迁到 Holding。保存重开，核对缩放幅值和历史请求。参照[跨步修改与传播](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-intstepmodify.htm)。
6. 在 concrete 上创建重力 GravityZ。分量 T 应被拒绝，改成 disp_z 和 −9.81，按 [MOOSE Gravity](https://mooseframework.inl.gov/source/kernels/Gravity.html)核对输入。创建 Heating 热传导步，预览周期 3 的执行器，返回后抑制 Heating。预览只复制模型并投影目标步，不产生作业。

## B　接触与约束

1. 按[面面接触](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itnhelpsurftosurfstd.htm)指定 Main，拒绝同面，再把查找距离从 0.1 改为 0.25，确认找到相距 0.2 的 Secondary。校验罚刚度、摩擦系数及容差。编辑时交换主从面再取消，生成片段应完全相同。
2. 选择小滑移，未确认“仅保存”时拒绝保存。勾选后可保存，但预检应阻断。改回有限滑移才恢复原输入。创建[通用接触](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEITNRefMap/simaitn-c-contactgeneralstd.htm) Exterior，包含全部外表面，排除 Main 与 Outer。编辑时改成指定表面对再取消，核对原排除对。当前仅支持一个包含对或一个排除对。抑制后解除阻断。
3. 按[绑定](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itnhelptied.htm)定义 Bond，位置容差 0.21。预检记录应带该约束的对象 ID。再次把 Secondary 作为从面，检查提示明确指出 Bond 并拒绝写入。抑制原约束。当前按同名从区域判重，不覆盖不同集合部分重叠的自由度冲突。
4. 按[内嵌区域](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itnhelptopicembedded.htm)先选 Outside，再选 Host。检查节点 19、20 的黄色标记，两点距宿主均为 2。宿主平均边长为 20，默认比例 0.05 对应容差 1。权重舍入值 1 被拒绝，恢复 1e−6。比例 0.03 和绝对值 0.2 同时设置时取较小值 0.2。改选 Rebar 后确认保存并重开，核对引用和容差。平均边长为本软件的近似尺度，复杂宿主仍需标定。

## MCP 与本地复测

两例均调用独立 gmp_mcp 进程核对只读权限、握手、工具列表、版本和对象。分析例另在隔离会话经原生 RPC 检验写入未授权、预检、幂等重放、过期版本、删除和撤权回读。未新增 MCP 工具，未提交远端作业。

```bash
set -e
cmake --build build -j4 --target gmp_ise gmp_mcp gmp_native_input_test gmp_ise_phase0_test
ctest --test-dir build -R '^gmp_(native_input|project_store)$' --output-on-failure
out=$(mktemp -d)
for stage in analysis contact; do
  GMP_PART_RECORD=1 GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER="cae_ui_r10_$stage" \
    GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise >"$out/$stage.log" 2>&1
  grep "cae_ui_r10_$stage PASS" "$out/$stage.log"
done
python3 tools/encode_part_ui_tour.py "$out" --batch R22
```

## 关键帧

[输出频率 · 67.53 秒](frequency.jpg)　[加载步 · 90.29 秒](loading.jpg)　[保持步 · 91.40 秒](holding.jpg)　[输出变量 · 92.68 秒](outputs.jpg)　[重力分量 · 118.13 秒](gravity.jpg)　[瞬态热传导 · 127.17 秒](heat.jpg)　[小滑移定义 · 167.12 秒](small.jpg)　[通用接触 · 175.01 秒](exterior.jpg)　[重复绑定 · 194.16 秒](duplicate.jpg)　[宿主外节点 · 202.94 秒](outside.jpg)　[宿主检查 · 208.33 秒](host.jpg)　[只读自测 · 131.39 秒](mcp.jpg)

## 本批录像索引

本机录制 219.60 秒，共 4392 帧，1368 × 804，20 fps。按字幕变更帧核对时间。时间从本批 MP4 的零秒算起，和旧总片分开计时。

| 编号 | 起止秒数 | 操作与检查 |
|---|---|---|
| R22-01 | [0.00–4.75](cae-ui-tour.mp4#t=0.00,4.75) | 分析步管理器，从 Initial 创建通用静力步 |
| R22-02 | [4.75–11.65](cae-ui-tour.mp4#t=4.75,11.65) | 自动增量，定位最小增量冲突，修改后检查迭代参数 |
| R22-03 | [11.65–17.55](cae-ui-tour.mp4#t=11.65,17.55) | 创建表格幅值，检查重复时间，输入三组线性插值数据 |
| R22-04 | [17.55–24.10](cae-ui-tour.mp4#t=17.55,24.10) | 创建体力，选择实体区域，大小设为 12 并绑定 Ramp |
| R22-05 | [24.10–30.50](cae-ui-tour.mp4#t=24.10,30.50) | Initial 创建左端固支，确认三个实体位移分量传递 |
| R22-06 | [30.50–37.70](cae-ui-tour.mp4#t=30.50,37.70) | 右端位移指定相对幅值，检查原曲线与缩放曲线 |
| R22-07 | [37.70–44.45](cae-ui-tour.mp4#t=37.70,44.45) | 创建全分量面压力，重新选择边界并复查载荷表 |
| R22-08 | [44.45–49.60](cae-ui-tour.mp4#t=44.45,49.60) | 场输出选择体区域，按每 0.25 时间单位请求材料变量 |
| R22-09 | [49.60–56.70](cae-ui-tour.mp4#t=49.60,56.70) | 第二个场请求检查间隔冲突，统一间隔后复核两个变量 |
| R22-10 | [56.70–65.40](cae-ui-tour.mp4#t=56.70,65.40) | 独立创建右端反力和左端平均位移历史请求，核对两个区域 |
| R22-11 | [65.40–77.85](cae-ui-tour.mp4#t=65.40,77.85) | 场输出改为每个增量，检查不同请求混用频率的冲突 |
| R22-12 | [77.85–81.75](cae-ui-tour.mp4#t=77.85,81.75) | 复制为 Holding，检查多活动步提交限制 |
| R22-13 | [81.75–88.75](cae-ui-tour.mp4#t=81.75,88.75) | 只在 Holding 把体力改为 24，取消幅值，核对原始步不变 |
| R22-14 | [88.75–91.75](cae-ui-tour.mp4#t=88.75,91.75) | 逐步输入预览，Loading 保留 12 和 Ramp，Holding 单独改为 24 |
| R22-15 | [91.75–96.75](cae-ui-tour.mp4#t=91.75,96.75) | 切到输出请求，核对材料变量、反力和平均位移，再返回管理器 |
| R22-16 | [96.75–100.75](cae-ui-tour.mp4#t=96.75,100.75) | 停用并恢复当前步体力，再恢复传递，检查生成输入 |
| R22-17 | [100.75–108.25](cae-ui-tour.mp4#t=100.75,108.25) | 按稳定标识上移与下移，取消删除，再确认迁移到 Holding |
| R22-18 | [108.25–111.95](cae-ui-tour.mp4#t=108.25,111.95) | 保存并重开，复核步标识、幅值、输出区域与状态格 |
| R22-19 | [111.95–120.25](cae-ui-tour.mp4#t=111.95,120.25) | 选择实体施加 Z 向重力，拦截错误分量，再设加速度为 −9.81 |
| R22-20 | [120.25–129.30](cae-ui-tour.mp4#t=120.25,129.30) | 建立瞬态热传导步，核对时间周期与执行器，不自动补建物理场 |
| R22-21 | [129.30–132.60](cae-ui-tour.mp4#t=129.30,132.60) | 启动独立 MCP 进程，核对工具、会话、对象和版本 |
| R22-22 | [132.60–135.85](cae-ui-tour.mp4#t=132.60,135.85) | 隔离授权自测，预检、幂等回放、过期版本拒绝及撤权回读 |
| R22-23 | [135.85–141.50](cae-ui-tour.mp4#t=135.85,141.50) | 相互作用管理器，检查通用接触限制并创建面面接触 |
| R22-24 | [141.50–146.00](cae-ui-tour.mp4#t=141.50,146.00) | 选择主面和从面，拒绝同面后重新指定 |
| R22-25 | [146.00–148.40](cae-ui-tour.mp4#t=146.00,148.40) | 搜索间隙，从 0.1 放宽至 0.25，定位相距 0.2 的从面 |
| R22-26 | [148.40–157.50](cae-ui-tour.mp4#t=148.40,157.50) | 交换主从面后复原，校验摩擦系数、罚刚度及切向容差 |
| R22-27 | [157.50–164.80](cae-ui-tour.mp4#t=157.50,164.80) | 编辑接触，取消交换，再切换无摩擦并回读输入 |
| R22-28 | [164.80–170.70](cae-ui-tour.mp4#t=164.80,170.70) | 小滑移仅保存定义，检查输入阻断，改回有限滑移 |
| R22-29 | [170.70–179.90](cae-ui-tour.mp4#t=170.70,179.90) | 通用接触包含所有外表面，排除 Main 与 Outer，抑制后复核输入 |
| R22-30 | [179.90–188.60](cae-ui-tour.mp4#t=179.90,188.60) | 约束管理器中检查未映射类型，创建绑定并指定位置容差 |
| R22-31 | [188.60–195.20](cae-ui-tour.mp4#t=188.60,195.20) | 同一从面再次绑定，提示原约束 Bond，取消后保留原件 |
| R22-32 | [195.20–200.90](cae-ui-tour.mp4#t=195.20,200.90) | 抑制绑定解除阻断，先选内嵌线，再指定实体宿主 |
| R22-33 | [200.90–203.30](cae-ui-tour.mp4#t=200.90,203.30) | 定位两个宿主外节点，拦截超差内嵌区域 |
| R22-34 | [203.30–207.40](cae-ui-tour.mp4#t=203.30,207.40) | 指定绝对容差和比例，使用较小容差，检查权重舍入范围 |
| R22-35 | [207.40–210.90](cae-ui-tour.mp4#t=207.40,210.90) | 重选宿主内的钢筋 Rebar，检查通过后保存 |
| R22-36 | [210.90–215.15](cae-ui-tour.mp4#t=210.90,215.15) | 重开模型，核对约束引用与阻断，抑制后复查接触输入 |
| R22-37 | [215.15–219.60](cae-ui-tour.mp4#t=215.15,219.60) | 启动独立 MCP 进程，核对工具、会话、对象和版本 |

视频 SHA-256 为 `8b349f89b669a1f78517cb21807ef880e24cdc1dd70f2171430448098f96f8a3`。
