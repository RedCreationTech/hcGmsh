# M1 · MCP 与人工建模交接测试提示词

适用于本轮构建的桌面程序和 MCP 服务。测试对象是一个材料和一个截面，目标为验证同一模型树、属性页、版本、引用和事务。无需安装 MOOSE、连接 LIMS 或启动 node138。

## 准备一次

1. 保留正在使用的工程，另开一个新版 GMP-ISE 测试窗口。若已有旧窗口占用默认端口，可在仓库根目录运行下面的第一行，给测试窗口分配独立端口。第二行用于配置另一 AI 的 MCP 服务启动命令，由客户端通过 stdio 启动，不必在终端再启动一份。
2. 在测试窗口里新建空工程，保持材料、截面、作业和结果为空。菜单“工具”里确认 MCP Live Bridge 已连接，再勾选 **允许本机 MCP 编辑当前模型 / Allow local MCP model edits**。切换工程或关闭桥后须重新勾选。该权限对连接此本机桥的客户端生效，测试结束取消勾选。
3. 确认 AI 使用重新编译后的 `gmp_mcp` 并重启其服务进程。若桥配置了 `GMP_MCP_BRIDGE_TOKEN`，两端通过本机环境配置同一个值，不在聊天里发送。未配置令牌时，同机其他进程也可访问已开启的桥，建议在隔离测试环境使用。
4. 已有新版窗口使用默认 18420 时，两端可继续沿用该端口，无需启用第二个桥。若工具列表没有下面三个名称，先检查启动路径和进程版本。不要把旧工具得到的结果当成本轮测试证据。

```bash
./build/gmp_ise --mcp-bridge=18421
./build/gmp_mcp --gui-bridge http://127.0.0.1:18421
```

本机 MCP 客户端的 stdio 配置示例如下。若使用默认端口，请将 18421 改为 18420。

```json
{
  "mcpServers": {
    "gmp-m1": {
      "command": "/Users/a123/Desktop/code/Gmsh-moose-parview/build/gmp_mcp",
      "args": ["--gui-bridge", "http://127.0.0.1:18421"]
    }
  }
}
```

## 提示词 A · 复制给新的 AI 会话

```text
请做 GMP-ISE M1 原生工程测试。只允许调用 cae_session_get、cae_model_read、cae_model_apply。
禁止改写文件、模拟点击、调用外部快照或求解服务。缺工具或权限时说明阻塞并停止，禁止替换路线。

1. 先调用 cae_session_get，报告 project_path、profile、session_id、project_uuid、model_revision、
   write_enabled、editor_busy、legacy。每次读写都带本次 session_id 和 project_uuid。
   若写入未开启、窗口忙、legacy=true、工程已有材料/截面/作业/结果，停止写入并报告。
   如果工程路径与我的测试窗口不符，也请停止。
2. 调用 cae_model_read 读取初始对象和 diagnostics。每次写入传最新 expected_revision，
   独立的新 request_id 和 operations。使用下列两个操作，先 dry_run=true，
   再读回确认预演没有新增对象或改变版本。之后换请求号 dry_run=false 一次提交整批。
   [
     {"op":"create","kind":"Materials","name":"M1_concrete","alias":"mat",
      "set":{"type":"ComputeIsotropicElasticityTensor","youngs_modulus":"30000000000","poissons_ratio":"0.2"}},
     {"op":"create","kind":"Sections","name":"M1_section","alias":"sec",
      "set":{"type":"SolidSection","material":"M1_concrete"}}
   ]
3. 用同一请求号和完全相同的正式请求再发送一次，应返回 replayed=true。
   重新读取文档，要求只多一个材料和一个截面，版本总共只加 1，记录两个真实 object_id。
4. 用新请求号做一次失败批处理。在同一 operations 内先 update 材料的 youngs_modulus 为
   "32000000000"，再 update 同一材料的 poissons_ratio 为 "0.6"。
   每个 update 使用 {"op":"update","object_id":"真实材料ID","set":{...}}。
   预期 INVALID_FIELD 且 field=poissons_ratio。即使客户端把它标为工具错误，也要继续读回。
   要求弹性模量仍为 30000000000 Pa，泊松比仍为 0.2，版本没有变化。
5. 在同一测试工程中用 rename 把材料改名为 M1_concrete_v2。
   确认材料 ID 不变，截面 material 自动同步为 M1_concrete_v2。
   再尝试按 ID 删除这个被引用的材料，预期 OBJECT_REFERENCED，两个对象均应保留。
6. 报告每步实际版本、ID、错误码和读回数值。草稿没有网格、体组、边界和分析步，
   应如实保留工作流诊断。不要宣称算例就绪。把最后的版本号记为 V，暂停等待我人工操作。
```

## 人工接管

在树上双击 `M1_concrete_v2`，切到“参数”标签。检查弹性模量 **30000 MPa**、泊松比 **0.2**。先改成 33000 MPa 后取消，再打开确认仍为 30000 MPa。然后改成 **31000 MPa** 并确定，关闭弹窗。核对截面仍引用同一个材料。继续在原 AI 会话发送 B。

## 提示词 B · 验证人工修改、旧版本保护与反向写入

```text
接续上一步，仍然只用三个 cae_* 工具。不要重建工程，不要提交求解。
1. 重新获取会话并读模型。核对会话、工程和对象 ID 与上一步一致，期望版本 V+1，
   材料模量 31000000000 Pa，截面仍引用 M1_concrete_v2。不一致立即停止。
2. 故意使用过期的 expected_revision=V，尝试将该材料的 youngs_modulus 改为 "32000000000"。
   预期 REVISION_CONFLICT。读回验证值仍为 31000000000 Pa，版本未变。
3. 改用刚读到的最新版本和新的 request_id，正式改为 "32000000000"。成功后再用新请求号
   和最新版本重复写入相同值，预期 changed 为空，版本只增加一次。
4. 读取材料和截面，确认 ID 未变、版本为 V+2、模量为 32000000000 Pa。
   输出步骤、预期、实测、通过与否和原始错误码。保留两个对象给我检查，禁止自动清理。
```

最后人工打开属性页的“参数”标签，应显示 **32000 MPa**。见[定向巡览实测截图](m1/M1-material-32000-MPa.png)。需要单测编辑冲突时，在属性弹窗未关闭时让 AI 用最新版本尝试修改，预期 `EDITOR_BUSY`，关闭前不应改变已提交值。测试完成后关闭 MCP 编辑权限。

## 如何判断结果

- 两个入口使用的材料 ID 一致，属性页 MPa 和接口 Pa 换算一致，失败不会留下半笔修改。
- 只比较模型版本增量，不假设初始版本为 0。记录重放响应来自原请求，当前状态以再次读取为准。
- 原生 M1 工具目前不提供建工程、保存、重开、划网格、求解或作业归档动作。请勿在本测试中要求生成位移云图。完整 R20/R30 交接见[开发方案](GMP-ISE%20MCP%20与%20CAE%20原生工程建模、作业及持久化一体化改造.md)第 9 节。
