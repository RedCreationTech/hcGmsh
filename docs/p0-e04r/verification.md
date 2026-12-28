# E04R · 局部播种时建集和按集重播种

[逐步实录](index.html) · [完整复测工程](seed_sets_project.zip) · [工程文件](SeedSets.gmp.yaml) · [几何](seed_sets.geo) · [最终网格](seed_sets.msh) · [测试记录](checks.txt)

## 从工程复测

将 seed_sets_project.zip 解压到新目录，打开 SeedSets.gmp.yaml。请保留同目录下的 seed_sets.geo。随工程保存的输入文件为空白占位，本例仅验证网格。复测时请使用副本，生成网格会写入 seed_sets.msh。工程保存于修改圆孔分段数之前，随附的网格则是修改后的参考结果。

1. 进入网格模块，选择“种子 → 边…”。点提示区的“集…”。选择 Mixed，确认列表下方显示 1 条边、1 个面、1 个体，合并后共 19 条不同的边。点“继续”，核对方法为“保持原设置”。取消后，原有分段与约束保持不变。
2. 勾选“单向偏置拾取”时，Mixed 不可继续。点“在视口中选择”返回，确认提示区仍有筛选、完成和取消操作。
3. 从选择集树双击 OpeningRims，核对列表定位该集。继续并保持原设置，两个孔各自保留原来的偏置方向和数量。
4. 按集选择 RoundRim，将 12 段改为 16 段，保持双向偏置比 2.5。点“应用”看预览，点“确定”提交。全选两区，指定二次楔形单元并生成。使用验证工具分别检查整件和左区。
5. 在独立目录复制同名几何，将圆孔半径从 5 改到 4 并重新导入。原集应提示几何已变化，不能仅根据相同边号恢复。

## 从几何开始

导入 seed_sets.geo。全局尺寸 3，两区分别沿正、负 Z 方向扫掠，采用楔形单元。圆孔上缘双向 12 段，比值 2.5，勾选“创建集”，命名 RoundRim。椭圆孔上缘双向 20 段，比值 2，反向到中心加密。Shift 加选两条孔边，沿用原分布，创建 OpeningRims。再依次选择左顶面、右体、圆孔上缘，建 Mixed。检查预览后取消不建集、空名称和同名不允许提交。保存后把工程和几何一起移到中文目录，再按上面步骤复测。

## 检查结果与范围

运行定向巡览 mesh_ui_e04_seed_sets 和 mesh_ui_e04_bore_sweep。可在仓库或总验收包根目录执行以下独立检查。

```sh
python3 tools/verify_e04_bores.py docs/p0-e04r/seed_sets.msh
```

左区 1072、右区 1104 个 WEDGE18。四层扫掠，五个高度上的圆孔和椭圆孔分别保留 16、20 个角节点。32 对界面共用 153 个节点，面积 240 mm²。MCP 只读检查核对握手、工具清单、对象及版本。

参照 [Abaqus/CAE 偏置播种](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnedgebiasedbtn.htm) 和 [按集或视口选择](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-edthelpmesheditselectelements.htm)。这里验证了播种时生成的几何选择集。旧物理组、孤立网格单元集、任意装配集未转换为播种集。外部几何依赖需保留相对目录。Windows 与 Abaqus 并排实测见 E01 第 134 项。
