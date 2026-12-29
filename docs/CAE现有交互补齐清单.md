# 现有交互补齐与验收清单

从 [R14～R24 逐功能实录](p0-r14-r24/index.html) 和 [25 项客户追踪表](CAE交互改造剩余任务清单.md) 反查。编号 U 追踪现有功能的补齐，新增入口按[手册排期](CAE手册交互实施清单.md)管理。完成一个本机用例只关闭该行的验证范围。

| 编号 | 原任务 | 操作、缺口和验收判据 | 状态 |
|---|---|---|---|
| U01 | R24 / 025 | 录制中重开管理器不能清空先前动作。停录后列表定位新宏，重名不得覆盖。 | R25 本机通过 · cae_ui_r13_transfer |
| U02 | R24 / 025 | 录制创建、修改、改名、删除临时对象并更新既有对象。回放后按一次撤销，恢复旧值，拒绝过期版本。 | R25 本机通过 · cae_ui_r13_transfer |
| U03 | R15、R23 / 001、023 | 切换视口时分离独立视角和联动视角，核验相机、当前会话、数据源，取消设置无副作用。 | [相机、场变量和帧通过](p0-r26/verification.md) |
| U04 | R14 / 024 | 给逐项复核补齐入口、焦点、点击数、按键、提示、取消落点和结果记录。未取得双端证据时不得填写一致。 | 本机通过 · 626 条可逐项填写并导出 |
| U05 | R24 / 025 | 多队列切到同地址也要清除旧状态，确认服务地址、队列和下拉项一致。 | [同地址切换通过](p0-r26/verification.md) |

## 工程与验收依赖

以下独立追踪，不计入上述界面通过数。每项细目和已有证据见[原计划第二节](CAE下一阶段Abaqus交互优化清单.md)。

| 编号 | 批次 | 待补能力或待验数据 | 验证方法 |
|---|---|---|---|
| [E01](E01-Windows与Abaqus双端验收.md) | R14～15 | Windows 包、客户旧库及多视口 | 解压包启动两个 EXE，复测入口与模型切换，对照同语言 Abaqus |
| E02 | R16～18 | 分支拓扑重绑、多解草图与样条内部约束、空间路径与自由曲面 | 长特征链、退化相切、非平行放样及拐点样件逐项读回 |
| E03 | R19～20 | 嵌套局部集、混合维度装配与非主平面镜像 | 重开后查稳定 ID、材料轴、跨实例引用、网格和真实提交 |
| E04 | R21 | 曲边与多点播种、多源扫掠、百万单元及双端质量指标 | 量测强制点、连通性、质量和峰值内存 |
| E05 | R22 | 连续多步、集中力与力矩、接触映射及部分重合域冲突 | 查输入、状态传递及真实场和时程 |
| E06 | R23 | 生产检查点、ODB、大场读取取消及混合单位 | 中断后恢复，与同输入完整求解逐帧比对 |
| E07 | R24 | 客户多实例文件、完整 INP、独立多服务及授权云端 | 客户样件往返，查队列资源、唯一编号、终态及文件 |

## E 系列定向记录

每行只认定所列判据。点击批次播放本机实录，复测需使用配套 MP4，录像不进入 Git。上表保留完整范围和工程待验项。

同一功能批次只保留最近一次验收通过的成片、时间轴、报告与播放页。不同功能的录像分别保留，供下表定位。定向录制用 `python3 -B tools/record_cae_batch.py --discard-frames 批次 步骤名=标题=截图目录`。使用独立截图目录，工具会在解码、章节和报告检查通过后回收该目录的时间戳 JPG。需要调试原始帧时省略该选项。离线包复核后删除解压副本。

| 范围 | 本次验证 | 结果及边界 |
|---|---|---|
| E02 | [E02 实录](p0-e02/index.html) · [复测](p0-e02/verification.md) | 样条内部点拖动、五点固定、撤销和 15° 终截面放样重开通过。任意多解和自由曲面待扩展。 |
| E02 | [E02B 实录](p0-e02b/index.html) · [复测](p0-e02b/verification.md) | 支承面重选、分支暂存和撤销、空间折线切削体积及 MCP 通过。任意三维导向边链仍待对照。 |
| E02 | [E02C 实录](p0-e02c/index.html) · [复测](p0-e02c/verification.md) | 两圆就近相切、内外切分支、同心与等径退化回退、撤销重做和 MCP 通过。 |
| E02 | [E02D 实录](p0-e02d/index.html) · [复测](p0-e02d/verification.md) | 直线段与圆上下两侧相切、切点与半径校核、重读、撤销重做及重复、穿心、超出线段时的回退已验证。 |
| E02 | [E02E 实录](p0-e02e/index.html) · [复测](p0-e02e/verification.md) | 线段与圆弧、两圆弧和圆与圆弧的相切。已验跨零度、有限切点、方向不符回退、重试、撤销重做、YAML 回读及 MCP。 |
| E02 | [E02F 实录](p0-e02f/index.html) · [复测](p0-e02f/verification.md) | 绘制线段、圆或圆弧时预选相切，创建图元时添加约束可关闭。已验有限切点、取消和重试、撤销重做、另存重开、MCP 读回。 |
| E02 | [E02G 实录](p0-e02g/index.html) · [复测](p0-e02g/verification.md) | 已有草图的自动约束，六项筛选、线性与角度容差。已验框选、取消、中键和完成、去重、冲突回退、重开和 MCP。 |
| E02 | [E02H 实录](p0-e02h/index.html) · [复测](p0-e02h/verification.md) | 样条端点与线、圆、弧、另一条样条端点相切。已验控制柄、撤销重做、重复约束、越界回退、重开及 MCP。 |
| E02 | [E02I 实录](p0-e02i/index.html) · [复测](p0-e02i/verification.md) | 样条内部与线段、圆、圆弧及另一条样条内部相切。已验拖动、切向差分、固定后冲突、重开和 MCP。复杂回折与多解仍待对照。 |
| E02 | [E02J 实录](p0-e02j/index.html) · [复测](p0-e02j/verification.md) | 对称回折样条按点选位置区分等距切点，框选采用稳定顺序。撤销重做、重开和 MCP 参数回读通过，自交分支做了候选级验证。双端等距规则待验。 |
| E02 | [E02K 实录](p0-e02k/index.html) · [计时与复测](p0-e02k/verification.md) | 240 个图元批量约束、重复执行、重开和 MCP 通过。2048 个图元的推断结果与原顺序一致，未对该规模做界面求解。 |
| E03 | [E03 实录](p0-e03/index.html) · [复测](p0-e03/verification.md) | 点与法向斜镜面、三级装配单域集、源部件加长后重开通过。混维局部集和生产实投仍待验。 |
| E03 | [E03B 实录](p0-e03b/index.html) · [复测](p0-e03b/verification.md) | 独立实例切分前后均可按源区域建立集合，两个集合在重开后均仅含目标实例的两个子体。混维、连续切分仍待验。 |
| E03 | [E03C 实录](p0-e03c/index.html) · [复测](p0-e03c/verification.md) | 视口点选独立实例单个子体，二次切分、撤销与重开后，源区域、上半体和顶层分别为 3、2、1 个体。网格节点范围及 MCP 引用均已核对。 |
| E03 | [E03D 实录](p0-e03d/index.html) · [复测](p0-e03d/verification.md) | 实体腹板与独立壳面在同一集合中选择、加减选和分维度指派。三级装配 5 个子体仅选 1 个，重开后质心、体积和 MCP 标识通过。 |
| E03 | [E03E 实录](p0-e03e/index.html) · [复测](p0-e03e/verification.md) | 腹板体、实体外表面、端边和顶点混选。重开后四个物理组的几何位置和网格节点通过，壳截面排除实体边界面，MCP 读回一致。 |
| E03 | [E03F 实录](p0-e03f/index.html) · [复测](p0-e03f/verification.md) | 斜面镜像副本混选面、边和顶点，切换局部与装配坐标。原位再次镜像后复核撤销、重做、重开、物理组、网格节点和 MCP。 |
| E03 | [E03G 实录](p0-e03g/index.html) · [复测](p0-e03g/verification.md) | 三级装配按子实例路径筛选镜像件的重合面、边和顶点。回源模型移动副本后，重开核对引用、实体归属、网格与 MCP。 |
| E03 | [E03H 实录](p0-e03h/index.html) · [复测](p0-e03h/verification.md) | 两级只读装配集随模型实例展现，双击返回源模型。复核移动前后四个物理组、网格和 MCP，验证重复引用与同名替换。 |
| E03 | [E03I 实录](p0-e03i/index.html) · [复测](p0-e03i/verification.md) | 创建和编辑实体外表面，两层引用后核对贴合面各自所属实体、独立节点、接触输入和 MCP。未提交求解。 |
| E03 | [E03J 实录](p0-e03j/index.html) · [复测](p0-e03j/verification.md) | 内部面选侧、壳面逐面翻转与双侧、改选和两层继承。重开后核对网格、MCP 与有向接触和压力同步拦截。限平面。 |
| E03 | [E03K 实录](p0-e03k/index.html) · [复测](p0-e03k/verification.md) | 镜像圆柱侧面与平端面混选、翻转和两层装配重开。反选后的本地表面与继承表面具有相同的 1143 个节点和 2188 个面单元，颜色与 MCP 复核通过。 |
| E03 | [E03L 实录](p0-e03l/index.html) · [复测](p0-e03l/verification.md) | 非等比缩放圆柱壳与实体顶面共选。核对壳面双侧改反侧、固定外表面提示、取消与重开、MCP 及顶层 1400 个三角形和 64 个四边形。 |
| E03 | [E03M 实录](p0-e03m/index.html) · [复测](p0-e03m/verification.md) | 壳面与内部面共选。两条视线分别预选五面和三面，验证前后轮选、右键、中键和取消。单独翻转切面后重开反选，复核 MCP 及共享切面上下两侧的 64 个四边形。 |
| E04 | [E04 实录](p0-e04/index.html) · [复测](p0-e04/verification.md) | 双定位点、圆弧坐标、四分区弯管共节点及百万 QUAD4 文件回读通过。双端质量对照待验。 |
| E04 | [E04B 实录](p0-e04b/index.html) · [复测](p0-e04b/verification.md) | 根据 CAD 导数自适应积分，长短轴比 10∶1 的椭圆四点最大误差 2.44e−12 mm。保留四分区共节点和正雅可比检查。 |
| E04 | [E04C 实录](p0-e04c/index.html) · [复测](p0-e04c/verification.md) | 单边折点参数 0.37 对应弧长 40%，折角与斜段播种成功。网格九个内部节点最大误差 1.18e−14 mm。 |
| E04 | [E04D 实录](p0-e04d/index.html) · [复测](p0-e04d/verification.md) · [坐标](p0-e04d/coordinates.csv) | B 样条两个折角之间只有 0.1% 的参数跨度。核对两个预览标记和网格文件的 24 个内部节点，复验扫掠与 MCP。 |
| E04 | [E04E 实录](p0-e04e/index.html) · [复测](p0-e04e/verification.md) · [坐标](p0-e04e/coordinates.csv) | 窄回折样条整边弧长复核，按数量生成 125 段。四个折角、124 个内部节点的坐标和顺序、分区扫掠及 MCP 通过。 |
| E04 | [E04F 实录](p0-e04f/index.html) · [复测](p0-e04f/verification.md) · [编号](p0-e04f/deviation.json) | 尺寸指标 → 几何偏差因子。本机带孔件 4,143 个 TET4 中 2,805 个计入统计，阈值 0.02 下 503 个超限编号逐个复算一致。已验证定位、集回选、文件变化与孤立网格保护及 MCP。 |
| E04 | [E04G 实录](p0-e04g/index.html) · [复测](p0-e04g/verification.md) · [两份工程](p0-e04g/projects.zip) | 工程搬迁和另存后在新进程回选 BoreGap，503 个编号与偏差统计一致。原几何丢失或被改动时仍可做普通检查。两次 MCP 只读自测通过。 |
| E04 | [E04H 实录](p0-e04h/index.html) · [复测](p0-e04h/verification.md) · [编号](p0-e04h/deviation.json) | 二次四面体按曲边计算几何偏差。2,805 个单元参与统计，阈值 0.000020 时高亮 420 个，编号、均值及最差值独立复算一致。已回归一阶带孔件与 MCP。 |
| E04 | [E04I 实录](p0-e04i/index.html) · [复测](p0-e04i/verification.md) · [混合网格](p0-e04i/hex27.json) · [楔形网格](p0-e04i/wedge18.json) | 二次扫掠保留 HEX27 与 WEDGE18 的节点。828 个异形单元交界面逐面核对，两个算例各 92 个超限编号与独立复算一致，两次 MCP 只读自测通过。 |
| E04 | [E04J 实录](p0-e04j/index.html) · [复测](p0-e04j/verification.md) · [四面体](p0-e04j/mixed_tet.json) · [楔形](p0-e04j/mixed_sweep.json) | 独立区域分别指派线性与二次，混选取消保留各区设置，共享边界阻止单侧升阶。按整件和单区复核 1,130 与 184 个超限编号，两次 MCP 只读自测通过。 |
| E04 | [E04K 实录](p0-e04k/index.html) · [复测](p0-e04k/verification.md) · [工程](p0-e04k/project.zip) · [网格](p0-e04k/beam.msh) | 工字梁两次切分，子区继承整梁类型，上翼缘单独改写。重开及重新生成后逐区核对。2,860 个 TET10，两处界面各 173 个共享节点，MCP 只读自测通过。 |
| E04 | [E04L 实录](p0-e04l/index.html) · [复测](p0-e04l/verification.md) · [几何](p0-e04l/shape_sweep.geo) · [网格](p0-e04l/shape_sweep.msh) | 相邻区域按六面体主导和纯楔形扫掠。保留混选取消前的设置，阻止单侧升阶。统一二次后按区验证，复算两侧体积和九节点共享面，MCP 只读自测通过。 |
| E04 | [E04M 实录](p0-e04m/index.html) · [复测](p0-e04m/verification.md) · [几何](p0-e04m/path_sweep.geo) · [网格](p0-e04m/path_sweep.msh) | 多选后逐体接受、反向、另选边。两相邻体沿厚度扫掠两层，独立体沿负 X 扫掠五层。检查共边冲突和混选取消，复算 304 个单元与层间连接，MCP 只读自测通过。 |
| E04 | [E04N 实录](p0-e04n/index.html) · [复测](p0-e04n/verification.md) · [线性](p0-e04n/opposite_linear.msh) · [二次](p0-e04n/opposite_sweep.msh) | 相邻区同轴反向扫掠，按实际层位检查兼容性，保留单元堆叠方向。复算两份网格有向体积和 8 对共面连接。同步重录 E04M 非平行路径冲突，MCP 两次通过。 |
| E04 | [E04O 实录](p0-e04o/index.html) · [复测](p0-e04o/verification.md) · [几何](p0-e04o/bias_sweep.geo) · [网格](p0-e04o/bias_sweep.msh) | 反向端面种子迁移、近端拾取和厚度加密。修正固定段数和偏置方向冲突。独立复算 600 个二次楔体与 81 个共享节点，MCP 只读自测通过。 |
| E04 | [E04P 实录](p0-e04p/index.html) · [复测](p0-e04p/verification.md) · [几何](p0-e04p/double_sweep.geo) · [网格](p0-e04p/double_sweep.msh) | 双向播种，按数量在两端加密，按尺寸在中心加密。视口反向、撤销、重选与偏置校验。复算六条轮廓和五层网格，MCP 只读自测通过。 |
| E04 | [E04Q 实录](p0-e04q/index.html) · [复测](p0-e04q/verification.md) · [几何](p0-e04q/bore_sweep.geo) · [网格](p0-e04q/bore_sweep.msh) | 圆孔 16 段与椭圆孔 20 段，分别按 2.5 与 2 的偏置比播种。混选保持原设置，独立检查弧长、孔壁和共面节点，MCP 只读自测通过。 |
| E04 | [E04R 实录](p0-e04r/index.html) · [复测](p0-e04r/verification.md) · [工程包](p0-e04r/seed_sets_project.zip) · [几何](p0-e04r/seed_sets.geo) · [网格](p0-e04r/seed_sets.msh) | 局部播种同步创建集，按边、面和体保存原始选择。3 个集随工程迁移，19 条边去重、重播种、同名几何变更保护与 MCP 只读自测通过。 |
| E04 | [E04S 实录](p0-e04s/index.html) · [复测](p0-e04s/verification.md) · [工程包](p0-e04s/mixed_seeds_project.zip) · [几何](p0-e04s/mixed_seeds.geo) · [网格](p0-e04s/mixed_seeds.msh) | 多边播种分别保留方法、偏置和约束。预览取消、统一段数、只改约束、单边反向、保存重开、共享节点复算和 MCP 只读自测通过。 |
| E04 | [E04T 实录](p0-e04t/index.html) · [复测](p0-e04t/verification.md) · [工程包](p0-e04t/pinned_seeds_project.zip) · [网格](p0-e04t/pinned_seeds.msh) | 多边保留、统一指定和移除弧长位置。三边混选、冲突拦截、重开、实际节点坐标和 MCP 只读通过。精确位置属于本软件扩展。 |
| E04 | [E04U 实录](p0-e04u/index.html) · [复测](p0-e04u/verification.md) · [工程包](p0-e04u/pinned_sweep_project.zip) · [网格](p0-e04u/pinned_sweep.msh) | 圆孔与椭圆孔多点播种、异向弧长、五层反向扫掠、冲突回退、187 个共享节点与 MCP 只读通过。 |
| E04 | [E04V 实录](p0-e04v/index.html) · [复测](p0-e04v/verification.md) · [工程包](p0-e04v/split_rims_project.zip) · [网格](p0-e04v/split_rims.msh) | 按角度扩选孔缘和孔壁，八段弧分别定位，六面体主导扫掠、187 个共享节点与 MCP 只读通过。 |
| E04 | [E04W 实录](p0-e04w/index.html) · [复测](p0-e04w/verification.md) · [网格](p0-e04w/feature_edges.msh) · [输入](p0-e04w/feature_edges.i) | 网格验证选单元，集中力选节点。二次六面体的 90° 阈值、重叠候选、五个点源、重开和 MCP 只读通过。 |
| E04 | [E04X 实录](p0-e04x/index.html) · [复测](p0-e04x/verification.md) · [网格](p0-e04x/curved_fan.msh) · [输入](p0-e04x/curved_fan.i) | 二次曲面接缝、四面共边与两个旋转相接实例的区域选择通过。七个点源均属 LEFT.BODY，重开及 MCP 只读通过。 |
| E04 | [E04Y 实录](p0-e04y/index.html) · [复测](p0-e04y/verification.md) · [网格](p0-e04y/partial_rims.msh) · [输入](p0-e04y/partial_rims.i) | 转角峰值 26.565° 位于原采样点之间。长弧与两段短弧局部重合，双向检查及外露段点选通过。右侧五个点源合计 −40 N，重开及 MCP 只读通过。 |
| E04 | [E04Z 实录](p0-e04z/index.html) · [复测](p0-e04z/verification.md) · [网格](p0-e04z/mixed_rims.msh) · [输入](p0-e04z/mixed_rims.i) | 一次和二次六面体近邻边，按视角轮选前后四个候选，确认、放弃、修饰键及角度重置通过。右侧三点合计 −24 N，重开及 MCP 只读通过。 |
| E04 | [E04AA 实录](p0-e04aa/index.html) · [复测](p0-e04aa/verification.md) · [网格](p0-e04aa/perspective.msh) · [输入](p0-e04aa/perspective.i) | 透视下修复弧线误选第三层。两条曲边和两条斜边按深度轮选，限定区域后排除原折线。真实节点 26、27、34 合计 −24 N，重开及 MCP 只读通过。 |
| E04 | [E04AB 实录](p0-e04ab/index.html) · [复测](p0-e04ab/verification.md) · [网格](p0-e04ab/clipping.msh) · [输入](p0-e04ab/clipping.i) | 修复曲边穿过相机平面时整边漏选。十二层交点收窄到四层后仍可正反轮选。两端在裁剪范围外时可点弧段，保留原边节点。右侧三点合计 −24 N，重开及 MCP 只读通过。 |
| E04 | [E04AC 实录](p0-e04ac/index.html) · [复测](p0-e04ac/verification.md) · [同机测量](p0-e04ac/measurements.json) | 百万 QUAD4 桌面质量验证，3,000 → 1,000,000 → 3,000，核对全部编号、末页定位及集回选。macOS Debug 单次联合高亮 4.397 → 1.262 秒，进程峰值 RSS 1.92 → 1.62 GiB，混阶四面体及 MCP 回归通过。 |
| E04 | [E04AD 实录](p0-e04ad/index.html) · [复测](p0-e04ad/verification.md) · [同机测量](p0-e04ad/measurements.json) | 百万 HEX8 中 8 个变形单元独立计算。核对内部最短边 0.875、百万编号、30,000 项回选和等长改写拒绝旧集。macOS Debug 单次打开 81.396 → 10.167 秒，立即回选 102.753 → 1.611 秒。带孔件偏差与 MCP 自测通过。 |
| E04 | [E04AE 实录](p0-e04ae/index.html) · [复测](p0-e04ae/verification.md) · [同机测量](p0-e04ae/measurements.json) | 百万三向扰动 HEX8，逐单元验证，独立复核 1,200 万条边。单次打开 76.872 → 130.379 秒。4,100 个单元与 Gmsh 对照，含八角点均正常、内部翻转的反例。MCP 只读自测通过。 |
| E04 | [E04AF 实录](p0-e04af/index.html) · [复测与双端网格](p0-e04af/verification.md) | 隐藏分析高亮仍保留所选范围的总数。核对四种筛选、尺寸条件、空集保护、回选、切换区域、同路径修复和独立 MCP 只读自测。 |
| E05 | [E05 实录](p0-e05/index.html) · [复测](p0-e05/verification.md) | 同设置连续总时间、集中力和等效力偶输入、共享从节点拦截通过。异构步骤、接触求解及生产场时程待验。 |
| E05 | [E05B 实录](p0-e05b/index.html) · [复测](p0-e05b/verification.md) | 同过程跨步启停、幅值时间、三步热膨胀杆件在 138 实算通过，已逐增量核对 CSV 和 Exodus。非线性状态、异构过程与接触仍待验。 |
| E05 | [E05C 实录](p0-e05c/index.html) · [复测](p0-e05c/verification.md) | 视口拾取、三分量集中力和力矩、删除后重生成。138 实算六个增量的支座反力、合力矩和卸载位移通过。限全局坐标与恒定分量。 |
| E05 | [E05D 实录](p0-e05d/index.html) · [复测](p0-e05d/verification.md) | 集中力按既有节点集选择，重叠集合按完整成员高亮，导入、修改、创建、重开和取消后仍为两条载荷、八个非零点源。已验只读 MCP 和网格过期拦截，未实算本试件。 |
| E05 | [E05E 实录](p0-e05e/index.html) · [复测](p0-e05e/verification.md) | 同一步内同集合的重复分量相加。两个集合共享节点时保留两条独立载荷，导入、修改和重开时逐点复核合力与抵消，MCP 只读通过。未实算本试件。 |
| E05 | [E05F 实录](p0-e05f/index.html) · [复测](p0-e05f/verification.md) | 五个静力步的集中力导入与调整。已验 OP=MOD 按方向替换、OP=NEW 清空和重新施加、17 个点源的启停时间、保存重开与 MCP。未提交求解。 |
| E05 | [E05G 实录](p0-e05g/index.html) · [复测](p0-e05g/verification.md) | 右侧五个操作按状态格启用。验证创建和修改的双向移动、停用后留空、首次停用格激活、继承值与幅值、重开及 MCP。取代 E05F 录像中的合并按钮，未提交求解。 |
| E05 | [E05H 实录](p0-e05h/index.html) · [复测](p0-e05h/verification.md) | 四步节点集集中力。两个方向分别选按步和总时间幅值，核对保持、卸载、恢复恒定、单步及连续输入、重开和 MCP，未提交求解。 |
| E05 | [E05I 实录](p0-e05i/index.html) · [复测](p0-e05i/verification.md) | 静力步集中力默认线性加载，修改初值、保持、反向及整批卸载。验证实际终值衔接、激活、停用、重开和 MCP。未提交求解。 |
| E05 | [E05J 实录](p0-e05j/index.html) · [复测](p0-e05j/verification.md) | 两节点实体力偶的表格幅值、静力斜坡、反向和卸载。核对方向、十个点源时间窗、反算力矩、取消、重开及 MCP。未提交求解。 |
| E05 | [E05K 实录](p0-e05k/index.html) · [复测](p0-e05k/verification.md) | 同一节点集、同一方向的不同幅值分行保留，逐时相加。核对原始步末合力、独立编辑、卸载、重开、歧义导入保护与 MCP。未提交求解。 |
| E05 | [E05L 实录](p0-e05l/index.html) · [复测](p0-e05l/verification.md) | 集中力视口点选、框选、追加和移除，临时节点随载荷存储，核对取消、重开、每节点分量与 MCP。未提交求解。 |
| E05 | [E05M 实录](p0-e05m/index.html) · [复测](p0-e05m/verification.md) | 节点选择工具栏，矩形、圆形和多边形，五种范围、空白清空和 Esc 放弃。重开和 MCP 已验，未提交求解。 |
| E05 | [E05N 实录](p0-e05n/index.html) · [复测](p0-e05n/verification.md) | 八单元实体的内外筛选、最近优先、三层重叠节点预选、右键和逐个确认，换视角、取消、重开与 MCP。未提交求解。 |
| E05 | [E05O 实录](p0-e05o/index.html) · [复测](p0-e05o/verification.md) | C3D10 与 C3D20 边中点参与集中力选择。逐个核对外部、内部及全部节点，重叠候选、点源、重开及 MCP。未提交求解。 |
| E05 | [E05P 实录](p0-e05p/index.html) · [复测](p0-e05p/verification.md) | 三维实体外表面压力新增总力分布，换面后按初始面积重算。重开、均布切换、输入片段、MCP 与独立面积复核通过。拦截选侧信息丢失，未提交求解。 |
| E06 | [E06 实录](p0-e06/index.html) · [复测](p0-e06/verification.md) | 大场取消、Pa 与 kPa 对比、参考检查点 9 帧通过。ODB 仅测适配合同，真实 ODB 与生产检查点待验。 |
| E06 | [E06B 实录](p0-e06b/index.html) · [复测](p0-e06b/verification.md) | 时程按总时间与分析步时间比较，138 两组实算数据按秒、毫秒对齐。旧记录无步信息时只显示总时间。[00:47.05～00:51.15](p0-e06b/index.html#E06B-15) 在 1368×739 窗口内检查两个分析步选择器和比较、关闭按钮，均完整可见。 |
| E06 | [E06C 实录](p0-e06c/index.html) · [复测](p0-e06c/verification.md) | 结果 → 步 / 帧。用 138 的三步七帧 Exodus 验证共享步初、按步切换、总帧联动、重开及视口位移分量。原生 ODB 待验。 |
| E06 | [E06D 实录](p0-e06d/index.html) · [复测](p0-e06d/verification.md) | 两个模型、三个归档作业同屏，分开联动帧导航和步内帧选择。核对 45 组时间和场值、同名作业重开与 MCP 会话。 |
| E06 | [E06E 实录](p0-e06e/index.html) · [复测](p0-e06e/verification.md) | 多视口时间历程动画，按帧和按时间、播放器与选择器、排除视口、四种模式和无效增量恢复。三份 Exodus 的 39 组帧与场值和 MCP 已核。 |
| E06 | [E06F 实录](p0-e06f/index.html) · [复测](p0-e06f/verification.md) | 活动步和帧选择、拖动反选、周期、同库多视口、结果树多选、按帧及时间播放。两视口和 X–Y 时程共 19 条读数已核，MCP 自动播放及定位已测。 |
| E06 | [E06G 实录](p0-e06g/index.html) · [复测](p0-e06g/verification.md) | 实数场比例因子动画，单活动帧、半周期和全周期、分离两视口与恢复、负比例切换求解帧。对照原始 Exodus 核验 36 条读数、MCP 状态和只读自测。 |
| E06 | [E06H 实录](p0-e06h/index.html) · [复测](p0-e06h/verification.md) | 归档历史输出的筛选、按步读取、临时图与另存。两条位移曲线和场图双向启动时间历程，已核对最近样本、独立线与符号、六处视频读数和 MCP。 |
| E06 | [E06I 实录](p0-e06i/index.html) · [复测](p0-e06i/verification.md) | 历史输出直接运算、组合表达式、积分、插值与端点外推、原始时间关联及回折。核验 8 处视频读数、重名与除零恢复和 MCP。 |
| E06 | [E06J 实录](p0-e06j/index.html) · [复测](p0-e06j/verification.md) | 拟合、插值、截断、平滑和线性化，核验 10 条曲线 72 个坐标、三条曲线的第 2 秒读数、不等间距恢复与 MCP。 |
| E06 | [E06K 实录](p0-e06k/index.html) · [复测](p0-e06k/verification.md) | 增加 11 个滤波和降采样运算符。使用合成信号核验截止增益、相位和抗混叠、非均匀插值、首尾条件、参数纠错与 MCP。 |
| E06 | [E06L 实录](p0-e06l/index.html) · [复测](p0-e06l/verification.md) | 仅含历史输出的作业、Hz 横轴、复数分量配对、会话级八种数值形式、临时曲线更新与保存快照。核对 81 个坐标及 MCP。 |
| E06 | [E06M 实录](p0-e06m/index.html) · [复测](p0-e06m/verification.md) | Exodus 配对节点场与单元场、三分量变形、谐波半周期和全周期、探针与静态幅值恢复。核对合成梁的 576 行读数和 MCP。 |
| E06 | [E06N 实录](p0-e06n/index.html) · [复测](p0-e06n/verification.md) | 混合步的基态、同频模态和扫频筛选、Riks 总弧长编辑、载荷比例因子及 MCP 帧坐标。核对八组 40 个场值。 |
| E06 | [E06O 实录](p0-e06o/index.html) · [复测](p0-e06o/verification.md) | 本机 Abaqus Python 只读入口。以模拟接口核对两个实例、6 帧、步边界重复时间、取消、缺失值和 MCP 定位。真实 ODB 待验。 |
| E06 | [E06P 实录](p0-e06p/index.html) · [复测](p0-e06p/verification.md) | 两个视口的符号合量、选定分量、变形与未变形形状、联动和独立谐波及同步缩放。核对 1080 组箭头起点、方向和着色值。 |
| E06 | [E06Q 实录](p0-e06q/index.html) · [复测](p0-e06q/verification.md) | 场输出工具栏、绘图状态同步与矢量样式。12 组读数覆盖变形、相机缩放、等长、抽样、分量和双视口。 |
| E06 | [E06R 实录](p0-e06r/index.html) · [复测](p0-e06r/verification.md) | 单独显示原形和变形，叠加云图和符号，切帧及切换视口。1116 条节点读数核对实际显示坐标、偏移和状态优先级。 |
| E06 | [E06S 实录](p0-e06s/index.html) · [复测](p0-e06s/verification.md) | 三维实对称张量的主分量与直接分量。复算 975 对箭头的位置、长度、拉压符号和主轴，覆盖内部单元、内部节点和两个视口。 |
| E06 | [E06T 实录](p0-e06t/index.html) · [复测](p0-e06t/verification.md) | 六分量复数应力的八种形式。解析复算 23 组状态、1849 对箭头，检查形心和节点、不同主轴、半周期动画、恢复和 MCP。 |
| E06 | [E06U 实录](p0-e06u/index.html) · [复测](p0-e06u/verification.md) | 模拟 ODB 的工程剪切、局部方向与复应力。两实例六帧、12 个显示状态、56 对箭头、错误方向回退及 MCP 已验。真实 ODB 待核。 |
| E06 | [E06V 实录](p0-e06v/index.html) · [复测](p0-e06v/verification.md) | 模拟 ODB 上创建固定直角轴，键入或点取三点，核对节点位移与复反力。六帧、12 个状态、192 条节点读数和 MCP 已验。Windows 与真实 ODB 待验。 |
| E06 | [E06W 实录](p0-e06w/index.html) · [复测](p0-e06w/verification.md) | 模拟 ODB 的三节点、圆心及单节点随动直角轴，按真实变形计算或排除变形。六帧、16 组轴系状态、256 条节点与箭头读数及 MCP 已验。真实 ODB 待核。 |
| E06 | [E06X 实录](p0-e06x/index.html) · [复测](p0-e06x/verification.md) | 模拟 ODB 的坐标系管理器、结果树高亮和布尔显示、重命名、多选删除及跨库隔离。13 组显示、8 个结果状态、128 条读数及 MCP 已验。真实 ODB 待核。 |
| E06 | [E06Y 实录](p0-e06y/index.html) · [复测](p0-e06y/verification.md) | 模拟双库、三个视口。关闭指定库，释放读取器和临时目录，核对未引用库、取消、重开及 MCP。真实 ODB 和 Windows 文件占用待验。 |
| E06 | [E06Z 实录](p0-e06z/index.html) · [复测](p0-e06z/verification.md) | 模拟 ODB，圆柱与球坐标的固定轴、单节点随动球心、变形影响与形心张量。已核 160 条节点记录、48 个形心符号及 MCP。真实 ODB 待核。 |
| E06 | [E06AA 实录](p0-e06aa/index.html) · [复测](p0-e06aa/verification.md) | 模拟 ODB，角度列表与筛选、取消、U 与 COORD 分量、模长、反力与恢复。已核 176 条云图、112 条符号及 MCP。真实 ODB 待验。 |
| E06 | [E06AB 实录](p0-e06ab/index.html) · [复测](p0-e06ab/verification.md) | 模拟 ODB，刚体变换两种范围、三点和圆弧随动、单点转角、共同平移、局部伸长与共线恢复。已核 16 组坐标轴、256 条节点、12 个形心符号和 MCP。真实 ODB 待核。 |
| E06 | [E06AC 实录](p0-e06ac/index.html) · [复测](p0-e06ac/verification.md) | 从当前静态视口选择会话轴与库内轴，按名称和类型过滤，轮换重叠项，取消或提交。模拟双库、80 条节点与 MCP 已核。 |
| E06 | [E06AD 实录](p0-e06ad/index.html) · [复测](p0-e06ad/verification.md) | 节点模式通过同名 INP 和模拟 ODB 集匹配固定局部方向。已核 176 条节点记录、96 个节点张量箭头、24 个形心符号、异常回退及 MCP。 |
| E06 | [E06AE 实录](p0-e06ae/index.html) · [复测](p0-e06ae/verification.md) | 分文件 INP 和数值参数支持节点方向。已核 5 个文件、128 条模拟节点记录、等长同时间改角、3 种异常回退、恢复和 MCP。 |
| E06 | [E06AF 实录](p0-e06af/index.html) · [复测](p0-e06af/verification.md) | 矢量与张量独立设置范围和标签。合成场复核 14 个视口状态、1,632 条记录、354 个数值标签、取消、换帧、视口继承和 MCP。 |
| E06 | [E06AG 实录](p0-e06ag/index.html) · [复测](p0-e06ag/verification.md) | 按部件实例创建、编辑和绘制结果显示组，保存到 GMP 工程或 XML。模拟双实例复算 22 个状态、224 条节点记录，核对重排后按名称加载、异常恢复、视口切换与 MCP。 |
| E06 | [E06AH 实录](p0-e06ah/index.html) · [复测](p0-e06ah/verification.md) | 按实例内标签、类型、材料、截面、实例与装配单元集筛选结果。模拟库 23 个状态、504 条节点读数、408 条外露面读数，核对跨帧、双层重排、视口隔离和 MCP。 |
| E06 | [E06AI 实录](p0-e06ai/index.html) · [复测](p0-e06ai/verification.md) | 按实例标签、实例与装配节点集筛选，区分相连节点和主动选入的节点。模拟库 26 个状态，269 条节点和 64 条网格点读数。核对独立节点、混选、三种顺序同时反转、视口和 MCP。 |
| E06 | [E06AJ 实录](p0-e06aj/index.html) · [复测](p0-e06aj/verification.md) | 按完整帧的结果值筛选节点或单元，含四种范围条件、共享节点外推和截面边界、平均阈值、动态空组与 XML。模拟库核对 24 个状态、384 个外推值及 MCP。 |
| E06 | [E06AK 实录](p0-e06ak/index.html) · [复测](p0-e06ak/verification.md) | 按运算顺序重算结果值与标签的组合条件。模拟双实例 42 个状态，覆盖空组、切帧、删除来源组、撤销重做、节点与单元反转、跨截面平均、XML、双视口及 MCP。 |
| E06 | [E06AL 实录](p0-e06al/index.html) · [复测](p0-e06al/verification.md) | 显示组工具栏拾取替换和移除，节点与单元从视口拾取、穿透框选和编辑列表。模拟双实例复核 21 个状态、344 条读数和四组 XML，覆盖正背面、重复编号、切帧中止及 MCP。 |
| E06 | [E06AM 实录](p0-e06am/index.html) · [复测](p0-e06am/verification.md) | 两份模拟库联动显示组。核对同名集合的不同成员、公共项、临时高亮、标签缺失、五种运算、工具栏拾取、排除视口、撤销和取消编辑。独立复算 55 个状态、1096 条点读数，MCP 只读自测通过。 |
| E06 | [E06AN 实录](p0-e06an/index.html) · [复测](p0-e06an/verification.md) | 实数三维张量七种指标、工程剪切、平均方向、矢量合量与节点平均顺序。模拟库复算 27 个状态、146 条显示点读数、6144 个贡献数据项、252 个工程剪切值和两条 XML 规则，含 MCP。 |
| E06 | [E06AO 实录](p0-e06ao/index.html) · [复测](p0-e06ao/verification.md) | 显示组跟随复数形式。模拟库复算 27 个状态、159 条视口点读数、9600 个贡献数据项和 252 对工程剪切值，含相位限制、包络、平均顺序、XML 与 MCP。 |
| E06 | [E06AP 实录](p0-e06ap/index.html) · [复测](p0-e06ap/verification.md) | 两个视口在同一求解帧逐角重算显示组。实测 Mises 区间、实数温度与复数剪切异或、空组重现、解除与恢复联动、暂停修改复数形式及结束恢复。复算 17 个状态、34 组视口记录和 305 条点读数，含 MCP。 |
| E06 | [E06AQ 实录](p0-e06aq/index.html) · [复测](p0-e06aq/verification.md) | 显示组随结果方向重算。从空组找回预定义方向节点，核对斜轴上的复数反力、工程剪切、共享面应力和单元矢量。圆柱和球坐标覆盖变形影响、方位角和仰角差。复算 26 个状态、104 条点记录和 76 条分量读数，含 MCP 只读自测。 |
| E06 | [E06AR 实录](p0-e06ar/index.html) · [复测](p0-e06ar/verification.md) | 在隔离后的实例上创建单节点轴。隐藏定义点后切换分析步，按三点轴、圆心轴、单节点转角和随动圆柱角度筛选另一实例。18 个状态、78 条读数及刚体回归、MCP 通过。 |
| E06 | [E06AS 实录](p0-e06as/index.html) · [复测](p0-e06as/verification.md) | 单元形心实数与复数矢量。核对斜轴、球坐标、圆柱坐标、谐波、显示倍率与实例隔离。17 个状态、152 条箭头及 464 条侧面读数、复数张量回归和 MCP 通过。 |
| E06 | [E06AT 实录](p0-e06at/index.html) · [复测](p0-e06at/verification.md) | 在 C3D8、C3D8R 的积分点绘制材料三轴，切换两种形状和叠加，检查三轴样式、积分点缺失和空帧恢复、实例与单元集。复算 1,682 根轴，单元矢量回归和 MCP 通过。 |
| E06 | [E06AU 实录](p0-e06au/index.html) · [复测](p0-e06au/verification.md) | 结果 → 截面点。模拟双实例 S4R 按类别选择壳底、壳顶和芯层，多选求交集，翻面切换云图。核对 13 个视口状态、23 条截面记录与 23 组积分点轴。实体方向回归、MCP 通过。 |
| E06 | [E06AV 实录](p0-e06av/index.html) · [复测](p0-e06av/verification.md) | 结果 → 截面点 → 包络。模拟 S4 在积分点、形心、单元节点按绝对值最大、最大、最小取临界值。核对 187 条采样和 20 个状态、临界层材料方向、铺层标签和着色。截面指派与截面点分开保存。S4R 回归及 MCP 通过。 |
| E06 | [E06AW 实录](p0-e06aw/index.html) · [复测](p0-e06aw/verification.md) | 结果 → 截面点 → 铺层。模拟 S4R 按名称筛选、按可用点取值，双面、材料轴、缺帧和取消恢复。两库按名称联动，缺层与缺类别保持原值。核对 53 条记录、23 个视口状态、包络回归与 MCP。 |
| E06 | [E06AX 实录](p0-e06ax/index.html) · [复测](p0-e06ax/verification.md) | 工具 → 查询 → 探查值。模拟双实例 S4，按视口、单元号和显示组取值。双面探查取底部，顶部、指定铺层、三种位置、直接分量、主值、标注、缺帧和清空退出均有记录。复算 5 段报告的 21 行与 29 个值。跨库回归与 MCP 通过。 |
| E06 | [E06AY 实录](p0-e06ay/index.html) · [复测](p0-e06ay/verification.md) | 节点探查。双实例同号节点、孤立节点、原始及变形后坐标、共享和贡献单元、截面边界、阈值、先后顺序、仅对显示单元平均。模拟实体样件复算 8 段共 37 行、50 个场值和 74 组坐标。壳单元回归与 MCP 通过。 |
| E06 | [E06AZ 实录](p0-e06az/index.html) · [复测](p0-e06az/verification.md) | 常规壳节点探查。以未变形壳法向夹角切分平均区域，按双面取底部、顶部和指定铺层追溯截面点、贡献单元及材料方向。模拟双实例 S4 复算 10 段报告共 23 行、28 个数值和 3 行缺值。实体节点回归与 MCP 通过。 |
| E06 | [E06BA 实录](p0-e06ba/index.html) · [复测](p0-e06ba/verification.md) | 编辑作业 → 提交 → 作业类型 → 恢复分析。检查点为空、输入变动、取消后再次提交均已定向验证。参考热膨胀算例续算与完整分析九帧一致，MCP 只读自测通过。 |
| E07 | [E07 实录](p0-e07/index.html) · [复测](p0-e07/verification.md) | 双实例变换、七个集合、原件逐字节回写、独立探测与本机参考计算通过。通用分析树、客户文件与授权云端待验。 |
| E07 | [E07B 实录](p0-e07b/index.html) · [复测](p0-e07b/verification.md) | 双实例 INP 中导入可编辑弹性材料与未指派实体截面，显式指定模量和密度单位、长报告滚动、编辑重开和[重名整批拒绝（02:09.65～02:17.90）](p0-e07b/index.html#E07B-28)。其余分析定义待补。 |
| E07 | [E07C 实录](p0-e07c/index.html) · [复测](p0-e07c/verification.md) | 文件 → 导入 → 模型。双实例 INP 生成命名物理组、截面指派和材料作用域，已验证高亮、视口重选、抑制恢复、重开、模型与 MCP 会话隔离。 |
| E07 | [E07D 实录](p0-e07d/index.html) · [复测](p0-e07d/verification.md) · [校核](p0-e07d/reference.txt) | 导入常规静力步、节点集零位移和恒定集中力。编辑增量、保存重开、MCP 读取 13 个对象。验证脚本补物理过程和输出后，138 实算双支座 5 帧位移、应力、反力通过。 |
| E07 | [E07E 实录](p0-e07e/index.html) · [复测](p0-e07e/verification.md) | 单静力步导入非零平移、默认线性加载与相对表格幅值。编辑负位移、重开、两条派生函数和 MCP 16 个对象通过，未另行求解。 |
| E07 | [E07F 实录](p0-e07f/index.html) · [复测](p0-e07f/verification.md) | 不同单元集的实体截面重叠。保留原集合，重叠区按最后一条有效指派取材料。已验管理器定位、抑制与恢复、预检、重开及 MCP，未提交求解。 |
| E07 | [E07G 实录](p0-e07g/index.html) · [复测](p0-e07g/verification.md) | 三步位移导入，九个自由度按行保留。检查局部幅值与总时间曲线、左右移、编辑、取消、重开、冲突和 MCP。未提交求解。 |
| E07 | [E07H 实录](p0-e07h/index.html) · [复测](p0-e07h/verification.md) | 同一单元集重复指派实体截面，保留源行号与指派次序，核对最后生效的材料、抑制恢复、预检、重开及 MCP。未提交求解。 |
| E07 | [E07I 实录](p0-e07i/index.html) · [复测](p0-e07i/verification.md) | 四步位移斜坡。修改首步后复核保持、反向、回零和总时间幅值衔接。单步与连续输入、重开和 MCP 已验，未提交求解。 |
| E07 | [E07J 实录](p0-e07j/index.html) · [复测](p0-e07j/verification.md) | 等间隔相对幅值导入、创建、修改、非法值与取消。核对四步输入、时间窗、重开和 MCP，单测检查位移缩放。未提交求解。 |
| E07 | [E07K 实录](p0-e07k/index.html) · [复测](p0-e07k/verification.md) | 平滑阶跃相对幅值导入、创建、编辑、重复时间拦截与取消。核对五次插值、步末保持、总时间传递、重开和 MCP。仅验证静力输入，未提交求解。 |
| E07 | [E07L 实录](p0-e07l/index.html) · [复测](p0-e07l/verification.md) | 周期、调制、指数衰减相对幅值。工具菜单、谐波系数、非法值、集中力换绑与恢复、时间跨度、保存重开及 MCP 已做本机复测。附四组输入片段和公式核算脚本，未提交求解。 |
| E07 | [E07M 实录](p0-e07m/index.html) · [复测](p0-e07m/verification.md) | 双实例实体截面、金属塑性各向同性硬化表。已验证两档应变率、两档温度、插删行、错误提示、保存重开、MCP 及属性关键字。当前求解接口拦截此行为，未提交作业。 |
| E07 | [E07N 实录](p0-e07n/index.html) · [复测](p0-e07n/verification.md) | 随动、多线性随动、组合硬化与循环硬化子选项。GUI 验证双背应力、软化参数、取消、重开与 MCP。单测另验稳定循环、半循环、十个背应力跨行及关键字回读。未提交求解。 |
| E07 | [E07O 实录](p0-e07o/index.html) · [复测](p0-e07o/verification.md) | Johnson-Cook 硬化及同名应变率子选项。GUI 核对 A、B 单位、温度顺序、参考应变率、两层取消、重开和 MCP。单测覆盖省略温度和关键字回读。未提交求解。 |
| E07 | [E07P 实录](p0-e07p/index.html) · [复测](p0-e07p/verification.md) | 各向同性硬化的幂律与屈服比。GUI 核对温度、场变量、草稿切换、重复速率、撤销编辑、重开和 MCP。组合硬化速率选项、循环硬化分速率曲线及字段占位另做定向单测。未提交求解。 |
| E07 | [E07Q 实录](p0-e07q/index.html) · [复测](p0-e07q/verification.md) | 模型 → 编辑关键字。塑性、循环硬化及速率卡，静态回复与 Chaboche 输入。GUI 核对插入、移除、放弃修改、取消、保存重开和 MCP。单测另验十组背应力和跨行换算。未提交求解。 |
| E07 | [E07R 实录](p0-e07r/index.html) · [复测](p0-e07r/verification.md) | 关键字编辑器跨页修改 25 条速率曲线，回车切页、错误定位、独立更改合并、冲突保存重开、手工解决、放弃与 MCP 回读。限三类材料卡，未提交求解。 |
| E07 | [E07S 实录](p0-e07s/index.html) · [复测](p0-e07s/verification.md) | 塑性和幂律 15、14 个场变量。GUI 核对右键读取、越界拦截、回车增行、删行、温度占位及 MCP。单测另验循环硬化、屈服比和 Chaboche 续行，未提交求解。 |
| E07 | [E07T 实录](p0-e07t/index.html) · [复测](p0-e07t/verification.md) | 材料表右键创建 XY 数据，工具菜单单图、管理器复制改名与编辑、双曲线叠图、结果树重绘、删除恢复及 MCP 原材料核对。仅本机会话，未提交作业。 |
| E07 | [E07U 实录](p0-e07u/index.html) · [复测](p0-e07u/verification.md) | 双视口独立绘图，创建、激活、平铺、叠图、最大化还原和删除，核对共享曲线改名、混合显示及 MCP 原材料。限本机双视口。 |
| E07 | [E07V 实录](p0-e07v/index.html) · [复测](p0-e07v/verification.md) | 独立设置 XY 坐标轴，核对范围、线性与分贝、主次刻度、标题、数字格式、两个视口和 MCP 源数据。仅本机单 X、Y 轴。 |
| E07 | [E07W 实录](p0-e07w/index.html) · [复测](p0-e07w/verification.md) | 两视口独立设置网格和图例，核对主次线、75% 正方形、内嵌拖动、两条曲线极值和对应应变、还原与 MCP。限本机单图表。 |
| E07 | [E07X 实录](p0-e07x/index.html) · [复测](p0-e07x/verification.md) | 双击曲线、批量修改线宽、符号频率、自动配色、改名与两视口独立显示。MCP 复核原始材料和指派。限本机会话。 |
| E07 | [E07Y 实录](p0-e07y/index.html) · [复测](p0-e07y/verification.md) | 双视口级联、最小化、短标题拖动记忆、还原、列表与键盘切换。检查真实遮挡、曲线归属和 MCP 材料。限本机双视口。 |
| E07 | [E07Z 实录](p0-e07z/index.html) · [复测](p0-e07z/verification.md) | 四视口绘图、单图和叠图、短标题排除、删除与编号跳转、重开后三份网格及选择性相机联动。图面像素和 MCP 原材料核对通过。限本机同模型。 |
| E07 | [E07AA 实录](p0-e07aa/index.html) · [复测](p0-e07aa/verification.md) | 联动公共历史变量、场输出公共列表扩展与同一主变量重新应用。三作业归档核对 21 组列表、21 组视口读数与 21 个曲线样本，含异常恢复和 MCP。 |
| E07 | [E07AB 实录](p0-e07ab/index.html) · [复测](p0-e07ab/verification.md) | 秒和毫秒场图、XY 单图和叠图时间同步，缺失单位保护与窄视口返回。30 组场读数、6 组曲线时间、3 个暂停画面的时间线和 4 个标记通过，含 MCP。 |
| E07 | [E07AC 实录](p0-e07ac/index.html) · [复测](p0-e07ac/verification.md) · [MCP 示例](MCP跨AI会话使用手册.md) | 30 个侧栏命令改用图标，顶部快捷按钮防裁字。新增无模板空白工程和桌面另存为，47 项工具已握手。Windows 缩放与双端实测待核。 |
| E07 | [E07AD 实录](p0-e07ad/index.html) · [复测](p0-e07ad/verification.md) · [狗骨头参数](p0-e07ad/dogbone.json) | 49 项工具。AI 可在桌面工程预检、分段画原生 XY 草图并拉伸。核对部件体积、保存重开和人工接手，待 Windows 复核。 |
| E07 | [E07AE 实录](p0-e07ae/index.html) · [复测](p0-e07ae/verification.md) · [双孔板参数](p0-e07ae/plate.json) | 50 项工具。按编号替换图元、增删约束、改驱动与参考尺寸。已验预演、冲突回滚、重开、桌面改尺寸、撤销和拉伸。 |
| E07 | [E07AF 实录](p0-e07af/index.html) · [复测](p0-e07af/verification.md) · [共享草图](p0-e07af/shared.json) | 显式重建两板三特征。核对预演、取消、切分失败回滚、修正重开及共节点界面。 |
| E07 | [E07AG 实录](p0-e07ag/index.html) · [复测](p0-e07ag/verification.md) | 三级切分失败，按编号预演并保留更改。修正后前两项自动恢复，第三项仍为手工抑制。 |
| E07 | [E07AH 实录](p0-e07ah/index.html) · [复测](p0-e07ah/verification.md) · [安装板参数](p0-e07ah/machine.json) | MCP 共 52 项。只读选面、定向直边、顶面通孔、侧槽、复制草图加料、到面切孔、求交预演、五项特征重建及重开通过。 |
| E07 | [E07AI 实录](p0-e07ai/index.html) · [复测](p0-e07ai/verification.md) · [双体参数](p0-e07ai/cells.json) | MCP 多轮廓拉伸、按体切孔、反序选体、改外径重建、逐体体积及重开通过。内孔换属或变成第三个实体时回滚。 |
| E07 | [E07AJ 实录](p0-e07aj/index.html) · [复测](p0-e07aj/verification.md) · [双圆参数](p0-e07aj/forms.json) | MCP 54 项。原生旋转与扫掠共享截面，检查半环和两根弯杆的体积、跨轴和断路回滚、重开及再次编辑。 |
| E07 | [E07AK 实录](p0-e07ak/index.html) · [复测](p0-e07ak/verification.md) · [接力数据](p0-e07ak/handoff.json) | 从旋转和扫掠特征双击同一草图，修改半径，跨轴失败与取消均保留草稿。确认后联动重建，重开可交回 MCP 编辑。 |
| E07 | [E07AL 实录](p0-e07al/index.html) · [复测](p0-e07al/verification.md) · [双孔数据](p0-e07al/branches.json) | 旋转和扫掠的偏心孔同时失效，MCP 返回两项原因并拒绝部分确认。桌面分别撤销和保留，重开后修正半径，恢复两个孔。 |
| E07 | [E07AM 实录](p0-e07am/index.html) · [复测](p0-e07am/verification.md) · [三盘样例](p0-e07am/cells.json) | 分离体域盲孔、孔底续钻、跨盘联合切削，两项直接失败影响四项特征。保留中盘原孔，重开后分两步修复，非独立实例更新。 |
| E07 | [E07AN 实录](p0-e07an/index.html) · [复测](p0-e07an/verification.md) · [构造轴数据](p0-e07an/axis.json) | 桌面和 MCP 指定有向旋转轴。斜轴、水平轴、偏置竖轴的正反半环体积、重心、重开和跨轴回滚通过。 |
| E07 | [E07AO 实录](p0-e07ao/index.html) · [复测](p0-e07ao/verification.md) · [构造线数据](p0-e07ao/guides.json) | 新建旋转部件默认竖轴，水平和角度构造线、取消再点选、同图三轴、六个体积和失败回滚。 |
| E07 | [E07AP 实录](p0-e07ap/index.html) · [复测](p0-e07ap/verification.md) · [螺距数据](p0-e07ap/pitch.json) | MCP 与基本旋转对话框分别控制转向和平移，检验端面姿态、体积、保存重开和共享草图重建。 |
| E07 | [E07AQ 实录](p0-e07aq/index.html) · [复测](p0-e07aq/verification.md) · [输入](p0-e07ap/pitch.json) | 对话框内方向图标控制视口箭头，取消恢复草图和相机。MCP 创建后由桌面反转旋向，端面实测通过。 |
| E07 | [E07AR 实录](p0-e07ar/index.html) · [复测](p0-e07ar/verification.md) · [输入](p0-e07ar/oblique.json) | 斜轴双圆、法向截面预览、联动与独立视口隔离，核对四个端面和两条预览轮廓。 |
| E07 | [E07AS 实录](p0-e07as/index.html) · [复测](p0-e07as/verification.md) · [输入](p0-e07ar/oblique.json) | 三视口保留朝向差，核对旋转、缩放、屏幕平移、红链、排除和重新加入，回读特征版本。 |
| E07 | [E07AT 实录](p0-e07at/index.html) · [复测](p0-e07at/verification.md) · [输入](p0-e07at/nested.json) | 四层嵌套的非圆截面、两孔两体、负向平移、扩孔与拒绝相交。端面、中段、体积及近壁孔回归通过。 |
| E07 | [E07AU 实录](p0-e07au/index.html) · [复测](p0-e07au/verification.md) · [输入](p0-e07au/shell.json) | 开放槽形截面旋转 450°，方向独立，法向倾转、三面无体、拒绝跨轴、延长翼缘与面组重开。 |
| E07 | [E07AV 实录](p0-e07av/index.html) · [复测](p0-e07av/verification.md) · [输入](p0-e07av/turn.json) | 桌面顶面选边、旋转加料和附加壳，独立 MCP 预演与提交加料、切削和壳。重开后共享边长 6 mm。 |
| E07 | [E07AW 实录](p0-e07aw/index.html) · [复测](p0-e07aw/verification.md) · [输入](p0-e07aw/hybrid.json) | 带壳面的单实体可继续旋转加料、切削及修剪壳面。MCP 验证面组、分割回退、五特征重建和 5.5 mm 共享边。 |
| E07 | [E07AX 实录](p0-e07ax/index.html) · [复测](p0-e07ax/verification.md) · [输入](p0-e07ax/split.json) | 桌面连切两槽，撤销后重开。MCP 核对 3 片壳归入原组、删除保护、6 个特征重建和三段共享边。 |
| E03 | [E03N 实录](p0-e03n/index.html) · [复测](p0-e03n/verification.md) | 单个独立实例，连开两槽后三片壳面沿用同一组。视口点选、装配生成与重开、MCP 引用核对通过。 |
| E03 | [E03O 实录](p0-e03o/index.html) · [复测](p0-e03o/verification.md) | 两层引用同一组开槽部件。在几何范围单选壳片，按子实例加减选。验证三级集合 3、2、1 个面、重开后的网格节点和 MCP 引用。 |
| E07 | [E07AY 实录](p0-e07ay/index.html) · [复测](p0-e07ay/verification.md) | 旋转壳双槽，整组和单片切换、截面覆盖和抑制恢复、两层模型实例继承、重开网格与 MCP 回读。未运行壳求解。 |
| E07 | [E07AZ 实录](p0-e07az/index.html) · [复测](p0-e07az/verification.md) | 壳片连续开第三条槽，保留抑制和覆盖关系，撤销还原。MCP 预演和提交核对一对二区域映射，重开实测网格。 |
| E07 | [E07BA 实录](p0-e07ba/index.html) · [复测](p0-e07ba/verification.md) | 编辑第二槽的受约束草图，重建第三槽。两个来源冲突时回滚，正常提交后核对六条指派、材料方向、重建与网格。 |
| E07 | [E07BB 实录](p0-e07bb/index.html) · [复测](p0-e07bb/verification.md) | 同组两片合并和再拆分，冲突回滚与四份保存网格复核。独立进程验证缺口与贯通槽互换。 |
| E07 | [E07BC 实录](p0-e07bc/index.html) · [复测](p0-e07bc/verification.md) | 支承面升高和绕 Y 轴转到侧面。两轮各修复四个引用，保留原特征、截面和材料方向。按保存网格对照局部几何。 |
| E07 | [E07BD 实录](p0-e07bd/index.html) · [复测](p0-e07bd/verification.md) | 顶面转至右侧面，比较全局参考向量与绑定草图的斜向量。核对附加角、关键字和 MCP 面查询。 |
| E07 | [E07BE 实录](p0-e07be/index.html) · [复测](p0-e07be/verification.md) | 选择法向轴 1、2、3，核对水平和倾斜平面上的旋转与投影。MCP 可查询纯壳，确认框、关键字、保存与重开均已验。 |
| E07 | [E07BF 实录](p0-e07bf/index.html) · [复测](p0-e07bf/verification.md) | 工具菜单查询截面和壳面材料方向。锥壳三轴、三槽柱壳换面、失效引用及 MCP 共 45 组三轴已核。 |
| E07 | [E07BG 实录](p0-e07bg/index.html) · [复测](p0-e07bg/verification.md) | 三点直角坐标系、实体方向、全局和局部旋转、取消、属性查询及失效引用。四套方向与关键字已复算。 |
| E07 | [E07BH 实录](p0-e07bh/index.html) · [复测](p0-e07bh/verification.md) | 视口拾取与提示区输入三点，预览、回退和两种空回车。四个独立基准和四组实体材料方向均经 MCP 复测。 |
| E07 | [E07BI 实录](p0-e07bi/index.html) · [复测](p0-e07bi/verification.md) | 柱面与球面实体材料方向。独立 MCP 定点查询、42 组局部三轴、30 条逐点诊断及六份 INP 已核。 |
| E07 | [E07BJ 实录](p0-e07bj/index.html) · [复测](p0-e07bj/verification.md) | 锥壳直角、柱面与球面基准，四片切分壳整组指派及单片改绑。独立核对 35 组三轴、四份 INP 及逐片查询。 |
| E07 | [E07BK 实录](p0-e07bk/index.html) · [复测](p0-e07bk/verification.md) | 锥壳与三槽柱壳的极轴奇点，独立核对三个交点、四段重合、切槽排除、69 组有效方向与五份 INP。 |
| E07 | [E07BL 实录](p0-e07bl/index.html) · [复测](p0-e07bl/verification.md) | 属性模块梁方向查询，直边、半圆曲梁与桁架覆盖。四片窄壳轴号成组避让，四视角像素检查与 20 组 MCP 样本复核。 |
| E07 | [E07BM 实录](p0-e07bm/index.html) · [复测](p0-e07bm/verification.md) | 自动高亮缺失截面的区域，保存部件集合。验证直线与圆弧、实体与分片壳、独立网格和 MCP 成员回读。 |
| E07 | [E07BN 实录](p0-e07bn/index.html) · [复测](p0-e07bn/verification.md) | 工具查询、属性指派和网格方向菜单。棕紫壳面、梁切向与轴对称法向。对照正反面像素、箭头、材料轴和重开后的 MCP 读数。 |
| E07 | [E07BO 实录](p0-e07bo/index.html) · [复测](p0-e07bo/verification.md) | 由 INP 导入 S3、S4、S4R 独立壳网格。按角度、单选、Shift、Ctrl、连续单元集、参考法向与全部反转。核对连接、类型、摘要、重开和导出。 |
| E07 | [E07BP 实录](p0-e07bp/index.html) · [复测](p0-e07bp/verification.md) | 二次壳与膜网格的弧边拾取、共边中点法向、参考与连续反向。复核六、八、九节点连接、单元集和节点集，区分几何重合但不同编号的边中点。 |
| E07 | [E07BQ 实录](p0-e07bq/index.html) · [复测](p0-e07bq/verification.md) | 体单元与二次壳、膜单元共存，反转只作用于壳膜。核对 C3D4、8、10、20 连接、混合集、共享节点、工程有效状态和 MCP。 |
| E07 | [E07BR 实录](p0-e07br/index.html) · [复测](p0-e07br/verification.md) | 法向指派中的遮挡拾取与拖选。按深度切换三层候选，选取实体背后的膜，检查参考法向、取消、拖选形状和范围。 |
| E07 | [E07BS 实录](p0-e07bs/index.html) · [复测](p0-e07bs/verification.md) | 固定逻辑像素范围检测近邻壳膜，保留等深候选。核对四倍缩放、背面与透视顺序、切换视角后撤销旧候选和遮挡。 |
| E07 | [E07BT 实录](p0-e07bt/index.html) · [复测](p0-e07bt/verification.md) | 单一独立网格导入实体、壳、膜均质截面，调整壳厚与积分点，保留指派并反转单元法向。保存重开、导出当前截面与两种弹性材料、二次导入与 MCP 通过。 |
| E07 | [E07BU 实录](p0-e07bu/index.html) · [复测](p0-e07bu/verification.md) | 复合壳逐层输入、积分规则和对称铺层。右键插入、偶数拦截、镜像及正负厚度坐标、反转重开、带属性重导和 MCP 通过。 |
| E07 | [E07BV 实录](p0-e07bv/index.html) · [复测](p0-e07bv/verification.md) | 均质壳和复合壳分析前积分。铺层均化、仅弯曲、反转重开、带指派重导、取消和 MCP 通过。刚度与真实求解待验。 |
| E07 | [E07BW 实录](p0-e07bw/index.html) · [复测](p0-e07bw/verification.md) | 节点厚度、端点插值、离散场编辑、负值定位、复合壳按节点显示堆叠、反转重开和 MCP 通过。膜的变厚度仅验输入。 |
| E07 | [E07BX 实录](p0-e07bx/index.html) · [复测](p0-e07bx/verification.md) | 壳与膜的单元厚度场。默认值、集合覆盖、同名共享、局部堆叠、取消、重导和独立 MCP 通过。 |
| E07 | [E07BY 实录](p0-e07by/index.html) · [复测](p0-e07by/verification.md) | 复合壳逐层厚度场。右键编辑与取消、对称限制、按单元层厚比例缩放、重导和独立 MCP 通过。 |
| E07 | [E07BZ 实录](p0-e07bz/index.html) · [复测](p0-e07bz/verification.md) | 复合壳旋转角的预设、均匀值与离散场。厚度和角度独立，单元堆叠、取消、六份分布重导和独立 MCP 通过。 |
| E07 | [E07CA 实录](p0-e07ca/index.html) · [复测](p0-e07ca/verification.md) | 复合壳直角坐标系。整体方向、逐层命名、独立改角、共线及积分方式拦截、反转重导与独立 MCP 通过。 |
| E07 | [E07CB 实录](p0-e07cb/index.html) · [复测](p0-e07cb/verification.md) | 柱面和球面逐层坐标系。极轴提示、反转重导前后单元中心六组材料方向、独立 MCP 读回通过。 |
| E07 | [E07CC 实录](p0-e07cc/index.html) · [复测](p0-e07cc/verification.md) | 铺层方向的视口和列表选择。命中、重合候选、取消回草稿、内外层独立角度、保存重开、导出和独立 MCP 通过。 |
| E06 | [E06BB 实录](p0-e06bb/index.html) · [复测](p0-e06bb/verification.md) | 在 138 用 hc_moose-opt 单进程实算。第四步半程停止，状态文件、网格分片与摘要检查，从第五步继续。CSV 字节相同，Exodus 九帧零容差比较通过。MCP 独立读回 29 个对象。 |
| E06 | [E06BC 实录](p0-e06bc/index.html) · [复测](p0-e06bc/verification.md) | 在 138 用两个 MPI 进程实算。第五步开始时中断零号进程。核对第四步九个文件、状态头及分片，恢复后仅运行第五至八步。九帧场值与 CSV 对照通过，MCP 读回 29 个对象。 |
| E06 | [E06BD 实录](p0-e06bd/index.html) · [复测](p0-e06bd/verification.md) | 在 138 上中断 MPI 零号进程的第五步状态头写入。第四步数据少一字节时禁用恢复。还原并确认后重算第五步，保留原始 CSV，核对重复时刻、九帧和 MCP。 |
| E06 | [E06BE 实录](p0-e06be/index.html) · [复测](p0-e06be/verification.md) | 第五步压缩分片写入中断，校验第四步压缩流与原件，恢复后保留三份原始时程。区分同名变量，三条曲线各 9、9、5 点，MCP 核对 33 个对象。 |
| E06 | [E06BF 实录](p0-e06bf/index.html) · [复测](p0-e06bf/verification.md) | 第五、第六步压缩网格写入连续中断，按文件保留两次续写位置，三份历史输出与完整分析一致。 |
| E06 | [E06BG 实录](p0-e06bg/index.html) · [复测](p0-e06bg/verification.md) | 两次恢复后合并选择范围不同的历史请求。按步序号绘图，保留步时间偏移，空区间提示并保留原图。 |
| E06 | [E06BH 实录](p0-e06bh/index.html) · [复测](p0-e06bh/verification.md) | 两次状态头写入中断，按续写位置保留同一时刻的重算值。分段时程原件保留，监控与 MCP 可查重算时刻。 |
| E06 | [E06BI 实录](p0-e06bi/index.html) · [复测](p0-e06bi/verification.md) | 回放四步接触计算日志，显示步内增量、缩步重试、时间增量和总时间。按历次日志恢复步内编号。 |
| E06 | [E06BJ 实录](p0-e06bj/index.html) · [复测](p0-e06bj/verification.md) | 超过 1 MiB 的日志按行分页，跨页查找与警告汇总。LIMS 实算对照运行中滚动窗口与下载后的三步记录。 |
| E06 | [E06BK 实录](p0-e06bk/index.html) · [复测](p0-e06bk/verification.md) | 日志滚动后保留步内编号与诊断。断开后按原编号补齐历史，在求解中复核增量、步时间与作业数量。 |
| E06 | [E06BL 实录](p0-e06bl/index.html) · [复测](p0-e06bl/verification.md) | 断网中保存与重开工程，保留进度及诊断。恢复连接后补齐增量，最终日志下载中断后按原编号重新取回。 |
| E06 | [E06BM 实录](p0-e06bm/index.html) · [复测](p0-e06bm/verification.md) | 未保存作业时强制退出测试客户端，新进程从本机回执恢复并按原编号重连，核对仅提交一次。 |
| E06 | [E06BN 实录](p0-e06bn/index.html) · [复测](p0-e06bn/verification.md) | 同一模型并排查看两份 LIMS 队列作业，单独断开、重连和关闭一个监控窗口。比较各自的步号、增量和结果。 |
| E06 | [E06BO 实录](p0-e06bo/index.html) · [复测](p0-e06bo/verification.md) | 三份作业分别排期，在管理器取消等待，在监控窗口终止运行。第三份继续求解，重开后用 MCP 比对编号与终态。 |
| E06 | [E06BP 实录](p0-e06bp/index.html) · [复测](p0-e06bp/verification.md) | 打开含十六兆以上单行的文件，跨页选中中文和带颜色标记的文字，前后循环查找，核对警告、失败页、缩步与续算。 |
| E05 | [E05Q 实录](p0-e05q/index.html) · [复测](p0-e05q/verification.md) · [平衡](p0-e05q/balance.txt) | 三步连续求解。端面压力、变幅集中力和力偶、完全卸载。138 上单进程核对七帧节点力、支座反力和力矩。重开与 MCP 回读通过。 |
| E05 | [E05R 实录](p0-e05r/index.html) · [复测](p0-e05r/verification.md) · [实算](p0-e05r/history.csv) | 一二阶混合外表面按曲率积分，拒绝混阶内表面和错配边中点。重开、预览、独立 MCP 通过。138 单个 HEX20 的二阶反力与节点力复核通过。 |
| E05 | [E05S 实录](p0-e05s/index.html) · [复测](p0-e05s/verification.md) · [实算](p0-e05s/history.csv) | 138 以单个作业计算不相连的 HEX20 和 HEX8，核对 84 个位移自由度、三帧反力和力矩。共节点拦截、重开、MCP 通过。 |
| E05 | [E05T 实录](p0-e05t/index.html) · [复测](p0-e05t/verification.md) · [实算](p0-e05t/history.csv) | 138 求解混阶非共节点重合平面绑定。主从面交换、方法选择、重开取消、MCP、三帧 4 对 13 节点的位移及传力通过。 |
| E05 | [E05U 实录](p0-e05u/index.html) · [复测](p0-e05u/verification.md) · [调整](p0-e05u/history.csv) · [保留](p0-e05u/keep/history.csv) | 138 节点分别求解间隙 0.04 的两种初始位置。超限预检、临界值、重开和 MCP 通过。只调整 13 个从面节点，三帧位移连续，反力与力矩平衡。 |
| E05 | [E05V 实录](p0-e05v/index.html) · [复测](p0-e05v/verification.md) · [时程](p0-e05v/history.csv) | 主面覆盖从面一半。分组高亮和 138 求解通过，核对 8 个绑定节点位移与传力、5 个自由节点的变形和零界面力，以及原始面 MCP 回读。 |
| E05 | [E05W 实录](p0-e05w/index.html) · [复测](p0-e05w/verification.md) · [显示节点及位移](p0-e05w/sets.csv) | 138 节点实算生成两个内部节点集。显示组高亮、合并、保存与半载复用，逐点对照 Exodus 坐标与位移。ODB 仅验证接口夹具。 |
| E05 | [E05X 实录](p0-e05x/index.html) · [复测](p0-e05x/verification.md) | 结果树双击创建和编辑，五种布尔运算、撤销重做、多选绘制和管理器同步，半载下取消编辑和恢复全部。 |
| E05 | [E05Y 实录](p0-e05y/index.html) · [复测](p0-e05y/verification.md) · [场数据](p0-e05y/field.e) · [时程](p0-e05y/history.csv) | 节点到面跨从面单元投影。138 实算 24 条运动学约束，核对主面权重、自由端、三帧位移与力矩，拦截错误编号。 |
| E05 | [E05Z 实录](p0-e05z/index.html) · [复测](p0-e05z/verification.md) · [调整场数据](p0-e05z/field.e) · [原位场数据](p0-e05z/keep/field.e) | 节点到面按最近点复核容差，两个外伸节点投到角点。138 实算调整与保留偏移两种工况，核对位移、传力及偏移力矩。 |
| E05 | [E05AA 实录](p0-e05aa/index.html) · [复测](p0-e05aa/verification.md) · [场数据](p0-e05aa/field.e) · [视口读数](p0-e05aa/sets.csv) | 混阶单对平面，4 个原始共享角点和 9 个投影节点分别检查。138 实算三帧位移和传力，显示组合并与半载复用通过。 |
| E05 | [E05AB 实录](p0-e05ab/index.html) · [复测](p0-e05ab/verification.md) · [场数据](p0-e05ab/field.e) · [视口读数](p0-e05ab/sets.csv) | 交叉切分平面，6 个共享节点含 2 个从面边中点，另 7 点投影。138 实算和显示组逐点复核通过。13 点全部共享仅验预检，另测输入生成。 |
| E05 | [E05AC 实录](p0-e05ac/index.html) · [复测](p0-e05ac/verification.md) · [场数据](p0-e05ac/field.e) · [视口读数](p0-e05ac/sets.csv) | 单对平面 13 点全部共享，零投影，138 实算。独立重算 36 个四面体的节点力，核对三帧传力与共享显示组。 |
| E05 | [E05AD 实录](p0-e05ad/index.html) · [复测](p0-e05ad/verification.md) · [场数据](p0-e05ad/field.e) · [视口读数](p0-e05ad/sets.csv) | L 形主面单对平面绑定，5 点共享、6 点投影、2 点自由。核对共边权重和升阶后的节点编号。138 实算、三组显示及跨帧复用通过。 |
| E05 | [E05AE 实录](p0-e05ae/index.html) · [复测](p0-e05ae/verification.md) · [场数据](p0-e05ae/field.e) · [视口读数](p0-e05ae/sets.csv) | 非共面折边，四片主面与两片从面完全吻合。验证面片反向、翘曲与错位阻断、折边权重及三帧传力。138 实算和显示组复用通过。 |
| E05 | [E05AF 实录](p0-e05af/index.html) · [复测](p0-e05af/verification.md) · [场数据](p0-e05af/field.e) · [视口读数](p0-e05af/sets.csv) | 双线性曲面，主从分区错开。修复几何实体号与物理组号不同导致的漏显。验证四点插值、换序、线框与填色切换、异常阻断、三帧传力和显示组复用。 |
| E05 | [E05AG 实录](p0-e05ag/index.html) · [复测](p0-e05ag/verification.md) · [默认场](p0-e05ag/field.e) · [保留偏移场](p0-e05ag/offset/field.e) | L 形马鞍面缺口。核对三维位置容差、分组、共边投影、断边与无效调整阻断。修正检查按钮裁切，138 双工况验证界面功与偏移力矩。 |
| E05 | [E05AH 实录](p0-e05ah/index.html) · [复测](p0-e05ah/verification.md) · [默认场](p0-e05ah/field.e) · [保留偏移场](p0-e05ah/offset/field.e) | 斜边截短折面。核对共边和三维斜边投影、容差切换、断边和错位阻断。138 实算两种工况并复核传力、界面功与偏移力矩。 |
| E05 | [E05AI 实录](p0-e05ai/index.html) · [复测](p0-e05ai/verification.md) · [调整场](p0-e05ai/field.e) · [保留间隙场](p0-e05ai/offset/field.e) | 带间隙折面按三维最近点和位置容差逐点筛选。验证坡面和折线阈值、交叉及穿透阻断。138 两组实算对照 50 个源节点、界面功与力矩。 |
| E05 | [E05AJ 实录](p0-e05aj/index.html) · [复测](p0-e05aj/verification.md) · [调整场](p0-e05aj/field.e) · [保留间隙场](p0-e05aj/offset/field.e) | 带间隙双线性曲面逐点筛选。核对面内、边、角点投影，固定容差对照初始调整。138 实算与独立迭代法核对 50 个源节点、三帧传力和界面功。 |
| E05 | [E05AK 实录](p0-e05ak/index.html) · [复测](p0-e05ak/verification.md) · [调整场](p0-e05ak/field.e) · [保留间隙场](p0-e05ak/offset/field.e) | 斜向分区曲面逐片确认间隙，比较面内、边与角点距离。检查换序、平移、局部交叉和同容差调整。138 实算与独立迭代法核对 50 个源节点、三帧传力和界面功。 |
| E05 | [E05AL 实录](p0-e05al/index.html) · [复测](p0-e05al/verification.md) · [场数据](p0-e05al/field.e) · [视口读数](p0-e05al/sets.csv) | 零间隙斜分区，四片双线性主面与两片从面完全吻合。验证零容差、调换面片、斜共边插值及偏离曲面的弦阻断。138 实算和显示组复用通过。 |
| E05 | [E05AM 实录](p0-e05am/index.html) · [复测](p0-e05am/verification.md) · [场数据](p0-e05am/field.e) · [支座反力](p0-e05am/history.csv) | 两对无摩擦接触。拒绝重复主从面，分别设置面积归一化和逐节点罚刚度。138 实算五帧压力、穿透量、位移和反力与解析解一致。MCP 回读两对定义通过。 |
| E05 | [E05AN 实录](p0-e05an/index.html) · [复测](p0-e05an/verification.md) · [场数据](p0-e05an/field.e) · [支座反力](p0-e05an/history.csv) | 从力学菜单编辑切向行为。两组摩擦系数、两级取消、作业摘要、十帧粘着和滑移、反力反向、分离及 MCP 回读通过。 |
| E05 | [E05AO 实录](p0-e05ao/index.html) · [复测](p0-e05ao/verification.md) · [场数据](p0-e05ao/field.e) · [支座反力](p0-e05ao/history.csv) | 两对接触共享 Steel。已验属性创建、取消、改名、复制、引用保护、删除副本、保存重开、MCP 回读和十帧往复滑移。 |
| E05 | [E05AP 实录](p0-e05ap/index.html) · [复测](p0-e05ap/verification.md) · [场数据](p0-e05ap/field.e) · [支座反力](p0-e05ap/history.csv) | 已验拉格朗日乘子法的压力相关摩擦。两组不同压力，三行数据插值，改错与取消、保存重开、MCP、十帧往复滑移及卸载。 |
| E05 | [E05AQ 实录](p0-e05aq/index.html) · [复测](p0-e05aq/verification.md) · [场数据](p0-e05aq/field.e) · [支座反力](p0-e05aq/history.csv) | 两对接触共用由两片平面组成的 Base。检查交换冲突、原位恢复、保存重开和 MCP。十帧结果与独立主面逐节点比对。 |
| E05 | [E05AR 实录](p0-e05ar/index.html) · [复测](p0-e05ar/verification.md) · [场数据](p0-e05ar/field.e) · [支座反力](p0-e05ar/history.csv) | 查找接触对、分离容差、候选高亮、交换、重名与整批提交。连续底座的共用主面，MUMPS 十帧实算、表外压力和 MCP。 |
| E05 | [E05AS 实录](p0-e05as/index.html) · [复测](p0-e05as/verification.md) · [场数据](p0-e05as/field.e) · [支座反力](p0-e05as/history.csv) | 候选表直接显示已有接触和绑定。核对列设置、名称筛选、排序、取消、交换冲突和整批提交。重开后检查引用、十帧传力与 MCP。 |
| E05 | [E05AT 实录](p0-e05at/index.html) · [复测](p0-e05at/verification.md) · [场数据](p0-e05at/field.e) · [支座反力](p0-e05at/history.csv) | 同列多选、右键编辑、全选和筛选。两对初始步面接触转为绑定再转回，复核回滚、标识、共享属性及十帧求解。 |
| E05 | [E05AU 实录](p0-e05au/index.html) · [复测](p0-e05au/verification.md) · [示例工程](p0-e05au/Balance.gmp.yaml) | 右键或工具栏重算网格与几何间隙。复查已有接触和绑定、取消、文件失效及重开。示例需保留同目录网格和 .work。 |
| E05 | [E05AV 实录](p0-e05av/index.html) · [复测](p0-e05av/verification.md) · [示例工程](p0-e05av/Balance.gmp.yaml) | 多选后合并接触对。重排后沿用首行，取消保留原对象，确定后保留一个标识。复算两个接触区的十帧反力。 |
| E05 | [E05AW 实录](p0-e05aw/index.html) · [复测](p0-e05aw/verification.md) · [折面网格](../tests/fixtures/cae/contact-ramp.msh) · [示例工程](p0-e05aw/Balance.gmp.yaml) | 常规页按角度延伸，高级页自动合并、过闭合和横向错位。三段主面共用一个低维块，两处从面独立求解。 |
| E05 | [E05AX 实录](p0-e05ax/index.html) · [复测](p0-e05ax/verification.md) · [示例工程](p0-e05ax/Balance.gmp.yaml) | 在视口补选漏检的接触对，切换高亮并删除误检项，重搜后保留手动行。复算两处传力，独立 MCP 回读通过。 |
| E05 | [E05AY 实录](p0-e05ay/index.html) · [复测](p0-e05ay/verification.md) · [含修改工程](p0-e05ay/History.gmp.yaml) · [实算工程](p0-e05ay/Balance.gmp.yaml) | 候选表批量选创建步。合并后保留修改和停用，恢复传递再连续计算三步。含属性变化的记录已验预览和拦截。 |
| E05 | [E05AZ 实录](p0-e05az/index.html) · [复测](p0-e05az/verification.md) · [实算工程](p0-e05az/Balance.gmp.yaml) | 同一合并接触对在反向步改用常数摩擦。九秒计算核对切换前后压力、滑移及支座反力。 |
| E05 | [E05BA 实录](p0-e05ba/index.html) · [复测](p0-e05ba/verification.md) · [实算工程](p0-e05ba/Balance.gmp.yaml) | 分析步编辑器的其他页设置默认载荷变化。实测接触摩擦从 0.2 线性降至 0.08。后续修改属性不再固定继承的接触面。 |
| E05 | [E05BB 实录](p0-e05bb/index.html) · [复测](p0-e05bb/verification.md) · [实算工程](p0-e05bb/Balance.gmp.yaml) | 摩擦表右键读文件、插删行与回车追加。常数线性过渡到压力表，卸载步继续查表，八点十一帧数值验证。 |
| E05 | [E05BC 实录](p0-e05bc/index.html) · [复测](p0-e05bc/verification.md) · [实算工程](p0-e05bc/Balance.gmp.yaml) | 压力表线性过渡到常数，按上一步收敛压力逐点核验。预览与作业摘要提示 GmpContact 扩展，138 单进程临时加载通过。 |
| E05 | [E05BD 实录](p0-e05bd/index.html) · [复测](p0-e05bd/verification.md) · [实算工程](p0-e05bd/Balance.gmp.yaml) | 两张压力表连续切换，双进程分布式合并面，在第七个增量中断后恢复。比较串行、双进程和续算的十四帧结果。 |
| E05 | [E05BE 实录](p0-e05be/index.html) · [复测](p0-e05be/verification.md) · [实算工程](p0-e05be/Balance.gmp.yaml) | 同一接触作业在两段摩擦变化期间各中断一次。核对两次恢复编号和历次日志，从 0006、0010 继续，逐帧比较三组结果。 |

## 138 节点实算复核

本轮通过 LIMS 向 hc_moose-opt 提交了以下三个小作业，终态均为 succeeded。可下载各卷的 model.i、history.csv 和 field.e 复核，无需再申请队列资源。对照对象为独立计算或平衡关系，Abaqus 同模型对算仍待完成。

| 复测资料 | 作业编号 | 判据与本次实测 |
|---|---|---|
| [E05B · 三步热膨胀](p0-e05b/verification.md) | job_20261227_091143_ng3w2k | [6 个增量](p0-e05b/reference.txt)的最大位移误差 1.419e-14 m，最大正应力误差 0.02278 Pa |
| [E05C · 集中力与力矩](p0-e05c/verification.md) | job_20261227_091642_wn6urh | [加载与卸载](p0-e05c/balance.txt)的最大力不平衡 5.515e-10 N，最大力矩不平衡 7.29e-9 N·m |
| [E07D · 双实例支座](p0-e07d/verification.md) | job_20261227_102200_nplhgo | [初始帧与 4 个增量](p0-e07d/reference.txt)的最大力不平衡 1.819e-12 N。[回放末帧位移与支座反力](p0-e07d/index.html#E07D-15) |

## 复核顺序与剩余工作

打开[离线验收总览](CAE交互与MCP验收.html)，按当前环境选择实录。各片由定向 GUI 自动化驱动，包含 Qt 点击事件、控件设值及程序回读。时间轴可逐项跳转，外部脚本单列在验收说明中。未取得双端录屏时，请把一致性一栏留空。

| 编号 | 仍需开发或补齐 | 签收所需证据 |
|---|---|---|
| E01 | 根据实机差异修正 Windows 布局、迁移或依赖 | 同版本包、中文路径和两档缩放、旧库副本、双端逐项录像与 MCP 记录 |
| E02 | 任意约束网络的多解、密集自交及极短跨距双样条的切点选择、密集重叠图元的求解性能与其他绘制推断、空间导向曲线与自由面重绑 | 长链重复失败后回滚、拓扑 ID 和几何量对照 |
| E03 | 自由曲面与同面多交点、双端拾取容差及工具栏对照、非等比缩放壳面与实体内外表面共选的双端限制及颜色对照、有向接触与压力求解映射、网格表面与孤立网格集的继承、多次修改源形状后的选区迁移、同一子实例内的重合项消歧 | 客户嵌套装配重开，核对材料轴、网格、跨实例载荷及真实求解 |
| E04 | 任意多源汇合、曲面上的回折、自交及更短跨距客户样条、双端质量阈值校准、旧工程无几何关联时的重建、原生与孤立区域混选、混阶共边过渡、非平移、共边非平行及不同层高的扫掠过渡、非等截面孔壁、通用几何集和跨实例集重播种、非相切多段轮廓、跨段统一弧长定位、高于二次的曲面转角极值、其他非流形分叉、同一条曲边多次进出裁剪范围及近共面交叉的消歧、大网格曲面细分精度、扫掠与自由四面体间的过渡、壳及孤立网格、跨布尔与多父项合并的类型继承、TET10、HEX27、WEDGE18 以外二次单元偏差、复杂裁剪曲面、百万非结构体网格与高阶几何偏差性能、首次打开耗时及连续切换大网格时的内存 | 同一网格在两端的坏单元编号、阈值、时间及渲染峰值 |
| E05 | 不同分析过程切换、非线性历史变量、局部坐标、曲边、混阶和其他高阶网格的内外筛选、边界容差、多视口与多实例重绑、自由手绘的客户需求确认、多节点变幅载荷及非线性响应、三次及以上曲面、折回面和多分支共边、部分吻合的斜分区与任意裁剪曲面、弯曲单元边和自由曲面绑定、面到面跨单元部分覆盖与多对绑定、复杂边缘的节点到面绑定、二维厚度、轴对称权重、其他压力分布与大变形实算、转角与随动载荷、接触属性的法向与热电选项、压力相关罚函数、速率和温度依赖与各向异性摩擦、曲面与高阶面检测、跨步类型转换、局部裁剪面间隙、换面与异步启停的接触合并、重分区和换进程数后的接触历史、输入文件指定摩擦幅值和接触类型切换实算、非共形接缝、过闭合调整、合并绑定实算、共享从面、通用接触和其他约束求解映射 | 非线性收敛、步间内部状态、平衡反力和接触场时程 |
| E06 | 真实 ODB 读取及多步帧切换、实时流超长行、大量诊断和 GB 级日志扫描性能、服务重启后的日志补齐、同刻到期和服务端持久排期、MOOSE 整片缺失、跨节点并行、其他版本布局、非线性历史变量和大检查点性能、队列续算、Explicit 恢复与 Restart 实机对照、材料方向的真实库及其他单元对照、壳与铺层 SORIENT、积分点场值、截面点包络的真实库与并列值、派生量、复数及密集标签、真实铺层名称与异构截面联动、同类别内逐单元缺样、连续壳及复合实体双面、真实壳截面点节点外推、膜及翘曲和非流形壳特征边界、各绘图状态共用特征角、超大模型探查性能、单元面探查、原始与变换坐标系读数、包络与复数探查、标注样式、报告格式和路径报告、真实库缺项及不同单元对照、复数张量的重根方向和包络双端复核、真实 ODB 工程剪切和局部方向复核、节点预定义方向的 ODB 内嵌四元数直读、超出 E06AE 范围的参数语法和输入文件、复数随动、刚体变换的多轴叠加与非 U 变形、曲线轴的极点与球心规则、曲线轴随动及壳面投影、角度变换的随动与奇点规则、其他距离场、视口拾取在遮挡和多屏缩放下的双端容差、坐标系写回、Windows 关闭真实 ODB 后文件占用、真实 ODB 显示组和大库性能复测、混合拓扑共享节点与空集行为、结果值筛选的真实复数 ODB、谐波动画复杂分区与大库性能、近重根包络、壳及截面点、方向退化、随动轴参考点隐藏的实机对照、不同缩放下俯视重合点的选择容差、曲线轴单元矢量的真实库双端对照、单元材料局部矢量及复数合量相位规则、复杂平均分区、混合对象反转与历史行为的双端核对、表面选择、重叠指派与复合铺层筛选、分组样式、模型库与结果库混合联动、部分失效的已保存组、被遮挡和隐藏成员的高亮、表面拾取、复杂遮挡下的候选消歧与框选边界、符号标签密集遮挡及限值与图例双端差异、叠加层边线分类与标签法向、跨库叠图 | 有许可的 ODB、同网格完整与恢复两套实算输出逐帧对照、双端绘图状态及偏移方向对照 |
| E07 | 旋转网格中的构造线对齐、重合构造线消歧、附加壳切开实体、多体内部边界、任意斜面重选、几何关联和装配级基准系、大规模方向标注与极端遮挡、极轴多重切触、投影退化定位与逐单元方向实算、任意裁剪自由曲面的方向采样、实体分裂后方向继承、拓扑改变后的部件集迁移、逐层方向的斜视角与多屏拾取、原生基准关联更新、近极轴容差、法向反转后各积分点方向实算、逐层与节点总厚度联合预览的双端检验、解析场、独立离散场管理、未引用场保留、装配的单元及节点厚度映射、膜节点分布界面、预积分刚度实算、非均匀坐标系与装配方向映射、逐区域铺层、载荷、接触、跨屏拾取容差及等深顺序的双端校准、极端翘曲及大网格拖选性能、不同阶共边过渡、膜的其他类型、非流形边及大网格曲面细分、近垂直和强翘曲单元参考方向、装配与加强层方向、几何部件网格连接与真实求解方向、空间变化角度、跨面组及局部无重叠壳片的属性迁移、多部件共享截面重建、旧网格补建与异源模型的截面继承、密集样条嵌套和多圈螺旋自交、三维罗盘沿模型轴联动、混合投影及不同旋转中心、空间路径、跨体合并与分裂、共享界面和同域不同支承面分支、实例级切分及多实例约束失败处理、曲面支承和多体复杂轮廓加工、样条相切与尺寸参数方程，INP 同集重复指派的双端差异、连续壳、正交各向异性、全模型层名冲突及铺层图、金属塑性求解映射、完整模型关键字编辑、隐藏网格数据相邻块的冲突、其他关键字的分页与合并、循环硬化分速率曲线的双端编辑验证、超过 256 个场变量的需求确认、材料表格的双端剪贴与多行操作、XY 数据双端重启与固定表格差异、跨模型失效结果重绑、模态、频率、Riks 与基态的自动归档及实算对照、多视口谐波动画及符号图的双端核对、比例因子单元场与符号图双端对照、非时间横轴在非采样时刻的标记对照、复数张量的多块共享节点及随动坐标投影、路径与结果选项持久化、平滑边界、线性化与滤波预充及默认参数的双端核验、原生 ODB 历史位置与截面点的公共列表、场变量扩展的双端对照、原生 ODB 的单位来源、跨单位动画与等距取样的双端对照、大量视口资源上限、浮动布局重开、双端最大化按钮迁移与窗口布局、多轴、轴位置、对数分段与双端样式复核、图例外置分区与字体的双端对照、多图表及曲线符号和配色的双端复核、损伤和其他非线性材料、其他分析过程、局部方向、求解相关幅值、响应谱与功率谱密度等其余幅值、转角、前序自由位移衔接、整批释放及接触、云端资源与任务生命周期 | 客户脱敏文件、获授权的两条独立队列及云端编号、终态、结果文件 |

[本轮 E01 执行说明](E01-Windows与Abaqus双端验收.md)与各卷复测说明可分别交给测试人员。完成本机定向用例不代表关闭上表整项。
