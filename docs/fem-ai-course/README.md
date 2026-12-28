# 《人工智能与有限元仿真》交互式实训课程与离线可视化读本

本目录包含面向 **GMP-ISE（hcGmsh）自主物理仿真软件** 配套建设的 3 专题、13 天、20 个完整交互实验的培训与学习资料，全部核心数值算法均采用纯 Clojure 实现，并与本仓库 `gmp_ise` / `gmp_mcp` 虚拟试样求解闭环实机联动。

## 目录结构

- [fem-ai-clerk-course/](fem-ai-clerk-course/) — **Clojure Clerk 交互式课程笔记本与纯 Clojure 数值引擎**
  - `notebooks/index.clj`：课程总览与 20 实验学习路线
  - `notebooks/topic1_ai_fem.clj`：专题一（Day 1–5，AI 赋能有限元与结构健康监测，Lab 1–7）
  - `notebooks/topic2_pinn_neural_ops.clj`：专题二（Day 6–9，物理信息神经网络 PINN 与神经算子 FNO/DeepONet，Lab 8–14）
  - `notebooks/topic3_concrete_ml.clj`：专题三（Day 10–13，混凝土细观力学与本构代理模型，Lab 15–20）
  - `notebooks/lab_gmp_live_workbench.clj`：GMP-ISE 实时 MCP 联机实训工作台
  - `src/fem_ai/algo/`：全部 20 个实验的纯 Clojure 数值计算内核与内置实时计算端点（`127.0.0.1:18440`）
  - `src/fem_ai/gmp_mcp.clj`：Streamable HTTP JSON-RPC 2.0 MCP 客户端（`127.0.0.1:18430`）
  - `test/fem_ai/algo/`：纯 Clojure 数值与调度单元测试（69 tests / 2,954 assertions）
- [fem-ai-visual-book/](fem-ai-visual-book/) — **零依赖单文件离线交互式可视化读本**
  - `index.html`：已预渲染全量 KaTeX 数学公式并内联 WOFF2 字体，无任何外部 CDN 依赖，直接双击或本地静态服务即可离线浏览
  - `kernels_topic1.js` / `kernels_topic2.js` / `kernels_topic3.js`：20 个中文工程交互画布渲染内核
  - `sim_data/`：来自 GMP-ISE 实机求解的 6 组虚拟试样载荷-位移曲线与 VTK 应力/应变云图
  - `build_visual_book.py`：读本重打包脚本（重构建时通过 `KATEX_DIST` 环境变量指定本地 KaTeX `dist` 目录）

## 快速上手

### 1. 直接浏览离线交互读本（零环境依赖）

在浏览器中直接打开 `docs/fem-ai-course/fem-ai-visual-book/index.html`，或启动任意本地静态服务：

```bash
cd docs/fem-ai-course/fem-ai-visual-book
python3 -m http.server 18480 --bind 127.0.0.1
# 访问 http://127.0.0.1:18480/index.html
```

### 2. 启动 Clojure Clerk 交互式课程（含 JVM 实算服务）

前置依赖：JDK 17+ 与 Clojure CLI（`clojure`）。

```bash
cd docs/fem-ai-course/fem-ai-clerk-course

# 运行全部纯 Clojure 单元测试
clojure -M:test -e "(require 'clojure.test 'fem-ai.algo.topic1-test 'fem-ai.algo.topic2-test 'fem-ai.algo.topic3-test 'fem-ai.algo.dispatch-test) (let [{:keys [fail error]} (clojure.test/run-tests 'fem-ai.algo.topic1-test 'fem-ai.algo.topic2-test 'fem-ai.algo.topic3-test 'fem-ai.algo.dispatch-test)] (System/exit (if (zero? (+ fail error)) 0 1)))"

# 启动 Clerk 课程服务（http://localhost:7777）与实时 Clojure 计算端点（http://127.0.0.1:18440）
clojure -M -e "(require 'user) (user/start-clerk! {:port 7777 :browse? false}) @(promise)"

# 可选：导出静态 HTML 构建产物到 public/build/
clojure -M -e "(require 'user) (user/build-static!)"
```

### 3. 联动 GMP-ISE 实机桌面端与 MCP 服务

完成本仓库编译后，启动桌面端桥接与 Streamable HTTP MCP 服务：

```bash
./build/gmp_ise --mcp-bridge=18420
./build/gmp_mcp --http 127.0.0.1:18430 --gui-bridge http://127.0.0.1:18420 --workspace ./demo_outputs
```

启动后，在 Clerk 工作台（`lab_gmp_live_workbench.clj`）或离线读本中的「一键同步至 GMP-ISE 视口」按钮即可实时调用 `127.0.0.1:18430` 驱动虚拟试样网格划分、求解与 VTK 云图刷新。
