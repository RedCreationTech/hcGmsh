# E04G · 搬迁工程后复核网格验证集与几何偏差

[分段实录](index.html) · [两份工程](projects.zip) · [首次验证](deviation.json) · [重开复核](reopened.json) · [定向测试与 MCP](checks.txt)

## 跟做与判定

1. 参照 [E04F](../p0-e04f/verification.md) 生成带孔件的一阶四面体网格。在网格 → 验证 → 尺寸指标中只检查几何偏差因子，阈值改为 0.02，创建集 BoreGap。文件 → 另存为 Plate.gmp.yaml。保留整个工程目录，包括隐藏的 .work。
2. 退出程序，复制工程目录至新位置，在新进程通过文件 → 打开选取新位置的工程。即使原始 GEO 可读且启用了自动重载和导入时划分，也应保留已有 MSH。进入网格模块，点“集”回选 BoreGap。通过“验证”重新选择部件，中键完成，复核几何偏差。4,143 个单元中 2,805 个参与统计，503 个超过阈值，逐个比对编号。
3. 另存为另一目录的 PlateCopy.gmp.yaml，打开副本，再次回选。检查两份工程各自的 .work/case 子目录都有网格和原几何 BREP。只在临时副本上移走 BREP，或改动其内容后重新打开验证。几何偏差应不可用，常规检查应可继续。恢复原文件后重新验证，超限编号、均值和最差值应一致。
4. 两阶段分别在“交换”中运行 MCP 只读自测。确认独立服务握手、工具列表、工程对象与版本一致，写权限仍关闭。未发起求解。

## 独立复核

解压 projects.zip 后分别打开 Plate 和 PlateCopy 内的工程。样例包将原始 GEO 和输入文件中的本机临时路径改成相对路径，MSH、BREP 和验证集保持原样。保留目录结构，从仓库或解压的验收包根目录执行 `uv run --no-project --with pyyaml python -B tools/verify_e04_reopen.py`。脚本核对工程内相对引用、两类文件摘要和两份报告，并按圆孔弓高独立复算超限编号。要重录，先将 GMP_E04_SAVE=1 用于 mesh_ui_e04_deviation，再复制其“交付”目录，设置 GMP_E04_REOPEN 为搬迁后的 Plate.gmp.yaml 绝对路径，在新进程跑 mesh_ui_e04_reopen。

## 对标与边界

依据 Abaqus/CAE 2026 的[保存模型数据库](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-dbsmdbsave.htm)、[打开模型数据库](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-dbsmdbopen.htm)和[验证单元](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnverifybtn.htm)。GMP 使用自己的工程格式和验证集入口。项目文件不能直接作为 Abaqus 的 CAE 数据库。Windows 和 Abaqus 实机需按 E01 第 122 项分别验证。两端独立划分时先记录连通性，编号仅在各自同一网格内比较。

本轮限保留了原几何的一阶 OCC 网格。旧工程无关联时不能反推原几何。重新划分后应重新验证。混合区域、二次网格、复杂裁剪曲面与百万单元性能待核。
