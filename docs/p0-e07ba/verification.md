# E07BA · 修改中间槽后重建壳片截面和材料方向

[分步实录](index.html) · [测试记录](checks.txt) · [MCP 使用手册](../MCP跨AI会话使用手册.md)

使用 [E07AZ](../p0-e07az/verification.md) 的三槽示例。部件有一个基体、附加旋转壳和三道槽，共五个特征。四片壳同属一个面组，均有 Thin 指派，其中两片由 Thick 覆盖。两片厚壳单独采用正 Y 材料方向，绕 3 轴附加旋转 15°。

| 视频 | 操作 | 核对内容 |
|---|---|---|
| [01](index.html#E07BA-01) | 在属性模块打开截面指派管理器，滚动到末两条。 | 应有四条薄截面、两条厚截面。两条薄截面被覆盖。 |
| [02](index.html#E07BA-02) | 在工程副本中试改第二槽为 Y=1.1～1.4 mm。 | 新片跨越原本属于薄壳、厚壳的两个区域。返回 REGENERATION_FAILED，不能自动选择较大一片。模型版本、部件、草图和指派保持原状。 |
| [03～04](index.html#E07BA-03) | 将第二槽从 1.5～2.0 mm 移到 1.6～2.1 mm。先预演再提交。 | 仍为一个闭环和四个重合约束。预演不落盘。两片更换区域编号，两片不变。第三槽不移动。提交只增加一次版本，同号重试返回原结果。 |
| [05～06](index.html#E07BA-05) | 在特征菜单对第二条槽执行重新生成，再看截面管理器。 | 重新生成后四个区域标识不再变化。六条指派顺序和覆盖关系不变。 |
| [07～09](index.html#E07BA-07) | 保存、重开、逐片查询，生成装配网格并用独立 MCP 进程回读。 | 原面的四个分片组应与整组覆盖相同的面。四片均有三角形，厚截面和材料轴只属于 Y 较高的两片。 |

## MCP 操作参数

第 2～4 步由定向用例调用桌面 MCP 请求处理函数。不是鼠标代画，字幕显示调用的意图。实际客户端先查会话、读回模型和第二条槽所引用的草图，再按[手册](../MCP跨AI会话使用手册.md)补齐公共字段。下面的 Python 代码只生成示例参数，编号仅适用于本例原始草图。请勿对其他草图照搬。

```python
def slot_change(sketch_id, low=1.6, high=2.1):
    corners = [[-2, low], [20, low], [20, high], [-2, high]]
    ops = [dict(op="remove_constraint", constraint_id=i) for i in range(1, 5)]
    for i in range(4):
        line = dict(type="line", points=[corners[i], corners[(i + 1) % 4]])
        ops.append(dict(op="replace", entity_id=i + 1, geometry=line))
    for i in range(1, 5):
        ops.append(dict(op="constrain", type="coincident", entity1=i,
                        role1="end", entity2=i % 4 + 1, role2="start"))
    return dict(sketch_id=sketch_id, regenerate=True, dry_run=True, operations=ops)
```

把这些参数交给 `cae_sketch_edit`。检查 `regeneration` 对应部件中的五个特征、四个 `shell_regions` 和两个一对一的 `shell_region_map` 项。核对版本后用新请求号和 `dry_run=false` 提交。检查 `cae_part_faces` 的 `shell_region`、`effective_section_id`，并从部件读回 `section_assignments`、`material_axes`、`material_angles`。约束重新创建后编号会变，下一次编辑要重新读取。

## 独立计算

四分之一圆的弧长为 9π mm。底边沿圆周从 Y=−3 增至 0，顶边从 3 增至 6。四片的平均宽度从下至上依次为 2、0.6、0.15、1.75 mm。对应面积为 18π、5.4π、1.35π、15.75π mm²，总和仍是 40.5π mm²。分别核对保存的三份 YAML 和 MSH 4.1 三角形节点，四片 Y 范围为 −3～0.5、1～1.6、2.1～2.25、2.75～6 mm，厚度依次为 1、1、3、3 mm。

## Windows 与 Abaqus 复验

在 Windows 解压目录的新 PowerShell 窗口运行。先修改验收资料目录。测试使用临时工程，不连接用户工程。完成后关闭该窗口。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'part_ui_e07_shell_history','native_shell_split_contract') {
  $env:GMP_TOUR_STEP_FILTER = $case
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  if ($case -eq 'part_ui_e07_shell_history') {
    python (Join-Path $review 'tests/verify_shell_sections.py') $env:GMP_SCREENSHOT_DIR --history
    if ($LASTEXITCODE -ne 0) { throw '壳片网格核对失败' }
  }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

参考 Abaqus/CAE [重新生成部件或装配](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsregenbtn.htm)和[截面指派管理器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignsectionmanage.htm)。双端实测时在同一几何上编辑第二槽并执行 Feature → Regenerate，记录指派变化。若提示失败，记录恢复选项并验证撤销。多来源拒绝属于本软件的数据保护规则，Abaqus 的实际处理方式待 E01 第 174 项对照。

本次 macOS 只跑两个定向用例。独立 stdio 写入用例另用六特征三片模型测试重建回执。未验证改变支承面、片数改变、跨组迁移、多个部件同时改写共享截面、旧工程缺网格或真实壳求解。
