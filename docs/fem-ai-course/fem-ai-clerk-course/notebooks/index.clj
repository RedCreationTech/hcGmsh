^{:nextjournal.clerk/visibility {:code :hide}}
(ns index
  (:require [nextjournal.clerk :as clerk]
            [fem-ai.gmp-mcp :as gmp]
            [fem-ai.viewers :as v]))

^{::clerk/visibility {:code :hide}}
(v/course-nav :index)

^{::clerk/visibility {:code :hide}}
(v/hero-banner
 {:badge "FEM–AI · GMP-ISE 工程实训"
  :title "人工智能与有限元仿真"
  :subtitle "全部 20 个交互式实验台均提供惯用的纯 Clojure 数值算法，可直接在 Clerk 或 REPL 中求值。13 天实训从柔性起重机建模到混凝土无损反演，结合 6 组 GMP-ISE 有限元云图与 9 项高阶力学分析核验模型。"
  :stats [{:value "3" :label "大专题"}
          {:value "13" :label "天系统实训"}
          {:value "20" :label "个交互式实验台"}
          {:value "6 组 / 9 项" :label "真实有限元云图 / 高阶 MCP 分析"}]})

^{::clerk/visibility {:code :hide :result :hide}}
(def ^:private topics
  [{:label "专题一" :duration "4 天 · 8 节实训"
    :title "人工智能有限元仿真"
    :description "从柔性起重机的参数化仿真出发，训练结构代理模型，完成损伤识别、刚度反演和可靠度分析。"
    :path "notebooks/topic1_ai_fem.clj" :action "进入专题一" :tone "teal"}
   {:label "专题二" :duration "5 天 · 7 节实训"
    :title "大模型、PINN、神经算子、Codex 与量子计算"
    :description "从偏微分方程弱形式出发，用物理信息网络 (PINN) 求解伯格斯方程，学习混合深能法与神经算子 (DeepONet)，最后用 Codex 复核量子门与干涉实验。"
    :path "notebooks/topic2_pinn_neural_ops.clj" :action "进入专题二" :tone "blue"}
   {:label "专题三" :duration "4 天 · 5 节实训"
    :title "机器学习混凝土性能预测"
    :description "比较强度预测模型，用 SHAP 解释单样本预测，再用雷达、超声和弹性波反演定位内部缺陷。"
    :path "notebooks/topic3_concrete_ml.clj" :action "进入专题三" :tone "ochre"}])

^{::clerk/visibility {:code :hide :result :hide}}
(def ^:private workbench
  {:label "实机工作台" :duration "MCP · 桌面端联动"
   :title "GMP-ISE 自主有限元 × MCP 参数化仿真实验台"
   :description "查看六组有限元算例和力学分析，检查参数化工况，并将所选算例同步到桌面端三维视口。"
   :path "notebooks/lab_gmp_live_workbench.clj" :action "打开实机工作台" :tone "dark"})

^{::clerk/visibility {:code :hide}}
(clerk/html
 {::clerk/width :wide}
 [:section.fem-home.not-prose {:aria-labelledby "fem-portal-heading"}
  [:style "
.fem-home {color:#17352f;line-height:1.55;margin:0.4rem 0 1rem}
.fem-home h2 {font-size:clamp(1.45rem,3vw,2rem);font-weight:760;line-height:1.25;margin:0 0 .6rem;letter-spacing:-.02em}
.fem-home h3 {font-size:clamp(1.06rem,2.2vw,1.38rem);font-weight:740;line-height:1.35;margin:0}
.fem-home .intro {color:#456058;margin:0 0 1rem}
.fem-home .portal-grid,.fem-home .steps {display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:1rem}
.fem-home .portal-card {display:flex;flex-direction:column;gap:.75rem;position:relative;padding:clamp(1rem,3vw,1.6rem);min-height:13rem;border:1px solid var(--edge);border-top:4px solid var(--accent);border-radius:1rem;background:linear-gradient(145deg,#fffdf8,var(--paper));color:var(--ink);text-decoration:none;transition:transform .18s ease,box-shadow .18s ease}
.fem-home .portal-card:hover {transform:translateY(-3px);box-shadow:0 10px 28px #17352f24}
.fem-home .portal-card:focus-visible,.fem-home summary:focus-visible,.fem-home .matrix-scroll:focus-visible {outline:3px solid #bd720d;outline-offset:4px}
.fem-home .teal {--ink:#143d34;--edge:#bed6cc;--accent:#16846c;--paper:#e5f3ec}
.fem-home .blue {--ink:#233961;--edge:#c7d3e8;--accent:#516eb5;--paper:#edf1fb}
.fem-home .ochre {--ink:#543721;--edge:#e6d1b1;--accent:#aa691b;--paper:#fbedd7}
.fem-home .dark {--ink:#f1fbf3;--edge:#24675a;--accent:#79dbc2;--paper:#1c5047;background:radial-gradient(ellipse at 100% 0%,#2a695d,#143c34 72%)}
.fem-home .portal-meta {display:flex;flex-wrap:wrap;align-items:center;gap:.55rem;font-size:.8rem}
.fem-home .portal-meta strong {border:1px solid var(--accent);border-radius:100px;padding:.14rem .6rem}
.fem-home .portal-card p {margin:0;font-size:.94rem}
.fem-home .portal-action {display:flex;align-items:center;justify-content:space-between;gap:1rem;margin-top:auto;padding-top:.6rem;border-top:1px solid var(--edge);font-weight:720}
.fem-home .portal-action span {font-size:1.2rem;line-height:1}
.fem-home .specimen-grid {display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:.75rem}
.fem-home .specimen-grid figure {margin:0;overflow:hidden;border-radius:.8rem;border:1px solid #cdded5;background:#f7fbf8}
.fem-home .specimen-grid img {display:block;width:100%;height:auto;background:#132838}
.fem-home .specimen-grid figcaption {padding:.6rem .75rem;font-size:.86rem;font-weight:650}
.fem-home .analysis {margin-top:1rem;border:1px solid #c6d8ce;border-radius:.8rem;background:#f0f7f1}
.fem-home .analysis summary {padding:.8rem 1rem;font-weight:740;cursor:pointer}
.fem-home .analysis dl {display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,15rem),1fr));gap:.75rem;margin:0;padding:0 1rem 1rem}
.fem-home .analysis dl div {border-top:1px solid #c6d8ce;padding:.55rem 0 0}
.fem-home .analysis dt {font-weight:720}
.fem-home .analysis dd {margin:.18rem 0 0;color:#456058;font-size:.9rem}
.fem-home .matrix-scroll {overflow:auto;border:1px solid #c6d8ce;border-radius:.85rem}
.fem-home table {border-collapse:collapse;width:100%;min-width:49rem;background:#fffdf8;text-align:left;font-size:.9rem;line-height:1.5}
.fem-home .algo-table {min-width:36rem}
.fem-home thead {background:#17483e;color:#fffdf8}
.fem-home th,.fem-home td {padding:.66rem .8rem;vertical-align:top}
.fem-home tbody th,.fem-home tbody td {border-top:1px solid #d9e4db}
.fem-home tbody th {background:#e6f1e9;white-space:nowrap;font-variant-numeric:tabular-nums}
.fem-home .matrix-topic {min-width:5.4rem;color:#254e43;font-weight:700;background:#f0f6ef}
.fem-home .lab-id {display:inline-block;margin-right:.4rem;color:#176e58;font-family:ui-monospace,monospace;font-weight:780}
.fem-home .steps {list-style:none;padding:0;margin:0;counter-reset:fem-step}
.fem-home .steps li {counter-increment:fem-step;background:#f5f8ef;border:1px solid #d4e1d3;border-radius:.8rem;padding:1rem;display:grid;grid-template-columns:auto 1fr;gap:.75rem}
.fem-home .steps li::before {content:counter(fem-step);align-self:start;background:#17483e;color:#fff;border-radius:50%;width:2rem;height:2rem;display:grid;place-items:center;font-weight:760}
.fem-home .steps p {margin:.25rem 0 0;color:#456058;font-size:.92rem}
@media (max-width:760px) {.fem-home .specimen-grid {grid-template-columns:repeat(2,minmax(0,1fr))}}
@media (max-width:540px) {.fem-home .portal-grid,.fem-home .steps {grid-template-columns:1fr}.fem-home .portal-card {min-height:auto}}
@media (prefers-reduced-motion:reduce) {.fem-home .portal-card {transition:none}.fem-home .portal-card:hover {transform:none}}
"]
  [:h2#fem-portal-heading "课程入口"]
  [:p.intro "按专题推进，或直接进入实机工作台查看算例与端口状态。"]
  (into [:div.portal-grid]
        (for [{:keys [label duration title description path action tone]}
              (conj topics workbench)]
          [:a {:class (str "portal-card " tone) :href (clerk/doc-url path)}
           [:div.portal-meta [:strong label] [:span duration]]
           [:h3 title]
           [:p description]
           [:div.portal-action action [:span {:aria-hidden true} "↗"]]]))])

^{::clerk/visibility {:code :hide}}
(clerk/md
 "## 连接 GMP-ISE 与读取试样

运行下方 Clojure 单元格可检查 MCP 服务和桌面桥接状态，并读取课程内置的 6 组试样。状态为 Clerk 求值时的探测结果。离线时仍可查看试样、云图和曲线，三维视口同步需要 MCP 服务与桌面桥接均在线。")

^{::clerk/visibility {:code :show :result :show}
  ::clerk/no-cache true
  ::clerk/width :wide}
(let [{:keys [online? gui-bridge-online? checked-at]} (gmp/health)
      specimens (gmp/all-specimens)]
  (clerk/col
   {::clerk/width :wide}
   (clerk/html
    [:p {:role "status"}
     [:strong (if online? "MCP 服务在线" "MCP 服务离线")]
     " · " (if gui-bridge-online? "桌面桥接在线" "桌面桥接离线")
     " · " (count specimens) " 组试样"
     (when checked-at (str " · 检查时间 " checked-at))])
   (clerk/table
    {::clerk/width :wide}
    {:head ["试样" "材料" "标准" "汇总峰值载荷 (kN)" "曲线采样点"]
     :rows (mapv (fn [{:keys [title material standard data]}]
                   [title (or material "—") (or standard "—")
                    (or (:peak_force_kn data) "—") (count (:curve data))])
                 specimens)})))

^{::clerk/visibility {:code :hide}}
(let [{:keys [doe_thickness identifiability_mt20 identifiability_dogbone
              bayesian_al hsrc yield_locus creep hydrogen chaboche]
       :as bundle} (gmp/load-bundle)
      analyses [["厚度参数化试验设计 (DOE)"
                 (format "%d 个解析估算工况 · 2–10 mm · 峰值载荷 %.2f–%.2f kN"
                         (:point_count doe_thickness) (:min_peak_force_kn doe_thickness)
                         (:max_peak_force_kn doe_thickness))]
                ["MT2.0 参数可辨识度"
                 (format "费舍尔信息矩阵 (FIM) / 克拉美–罗下界 (CRLB) · D 最优性 %.2f · 条件数 %.1f"
                         (:d_optimality_score identifiability_mt20)
                         (:condition_number identifiability_mt20))]
                ["狗骨试样参数可辨识度"
                 (format "费舍尔信息矩阵 (FIM) / 克拉美–罗下界 (CRLB) · D 最优性 %.2f · 条件数 %.2e"
                         (:d_optimality_score identifiability_dogbone)
                         (double (:condition_number identifiability_dogbone)))]
                ["贝叶斯虚拟许用值主动学习"
                 (format "Ti-6Al-4V 后验 A 基准许用值 (A-Basis) %.1f MPa · 区间收窄 %.1f%%"
                         (:posterior_a_basis_mpa bayesian_al) (:ci_reduction_pct bayesian_al))]
                ["HSRC 混合迭代与 MAC 前馈逆补偿"
                 (format "界面均方根误差 (RMS) %.2f%% → %.2f%% · %d 轮"
                         (:initial_rms_error_pct hsrc) (:final_rms_error_pct hsrc)
                         (:iterations_run hsrc))]
                ["Hill48 双轴屈服面"
                 (format "ISO 16842 · %d 条加载路径 · 等双轴强化比 %.3f"
                         (count (:test_paths yield_locus)) (:equibiaxial_ratio yield_locus))]
                ["GH4169 高温蠕变持久"
                 (format "650 °C / 520 MPa · 持久断裂寿命 %.1f h" (:rupture_time_hr creep))]
                ["临氢慢应变速率拉伸"
                 (format "35 MPa · 伸长率 %.1f%% → %.1f%% · 氢脆指数 %.1f%%"
                         (double (:air_elongation_pct hydrogen)) (:h2_elongation_pct hydrogen)
                         (:hei_elongation_pct hydrogen))]
                ["SS304 循环棘轮（Chaboche 模型）"
                 (format "三背应力 · %d 周 · 累计棘轮应变 %.3f%%"
                         (:num_cycles chaboche) (:total_ratcheting_strain_pct chaboche))]]]
  (clerk/html
   {::clerk/width :wide}
   [:section.fem-home.not-prose {:aria-labelledby "fem-case-heading"}
    [:h2#fem-case-heading "真实有限元算例库"]
    [:p.intro "六组云图来自课程数据包的求解器导出。独立力学分析和实训演示的载荷、边界与材料条件见对应实验。"]
    (into [:div.specimen-grid]
          (for [[specimen-key caption]
                [[:tensile_q235_3d "Q235 标准拉伸 · GB/T 228.1"]
                 [:biaxial_3d "SS304 十字等双轴拉伸 · ISO 16842"]
                 [:thermal_3d "GH4169 热–结构全耦合 · 标距 650 °C"]
                 [:mt20_notch "MT2.0 双缺口与圆孔 · 多轴应力集中"]
                 [:senb_fracture "Al-6061-T6 三点弯断裂 · ASTM E1820"]
                 [:compression_2d "圆柱单轴受压 · GB/T 7314"]]
                :let [contour (get-in bundle [specimen-key :img])]]
            [:figure
             [:img {:src contour :alt (str caption "有限元云图") :loading "lazy"
                    :width 960 :height 416}]
             [:figcaption caption]]))
    [:details.analysis
     [:summary "展开 9 项高阶力学 MCP 分析"]
     (into [:dl] (for [[title detail] analyses]
                   [:div [:dt title] [:dd detail]]))]]))

^{::clerk/visibility {:code :hide}}
(clerk/html
 {::clerk/width :wide}
 [:section.fem-home.not-prose {:aria-labelledby "fem-algo-heading"}
  [:h2#fem-algo-heading "纯 Clojure 算法核心库总览"]
  [:p.intro "20 个实验台的数值实现按专题组织，只需 Clojure/JVM 即可运行。在 Clerk 或 REPL 中加载相应命名空间，再调用表中的函数。"]
  [:div.matrix-scroll {:role "region" :aria-labelledby "fem-algo-heading" :tab-index 0}
   [:table.algo-table
    [:thead
     [:tr
      [:th {:scope "col"} "命名空间与源码"]
      [:th {:scope "col"} "算法范围"]
      [:th {:scope "col"} "代表性可运行函数"]]]
    (into
     [:tbody]
     (for [[library source focus functions]
           [["fem-ai.algo.topic1" "src/fem_ai/algo/topic1.clj"
             "柔性起重机动力学、结构代理模型、热场、桁架、反演与可靠度"
             ["simulate-crane-mbd" "fit-gpr-rbf" "fit-gbdt" "solve-2d-thermal-field"
              "dft-magnitude-spectrum" "solve-2d-truss-fem" "inverse-identify-E" "form-reliability"]]
            ["fem-ai.algo.topic2" "src/fem_ai/algo/topic2.clj"
             "偏微分方程离散、物理信息网络 (PINN)、深能法、反应扩散、神经算子 (DeepONet) 与量子门"
             ["solve-poisson-fem-1d" "burgers-inverse-viscosity" "mdem-mixed-loss"
              "causal-pinn-weights" "gray-scott-pi-step" "deeponet-eval" "apply-gate"]]
            ["fem-ai.algo.topic3" "src/fem_ai/algo/topic3.clj"
             "混凝土强度预测、特征贡献分析 (SHAP)、调参、雷达缺陷识别与弹性波动"
             ["fit-elastic-net-cd" "fit-gbdt-ensemble" "exact-shap-values"
              "tpe-suggest" "conv1d-detect-peaks" "wave-pinn-residual"]]]]
       [:tr
        [:th {:scope "row"} [:code library] [:br] [:code source]]
        [:td focus]
        (into [:td] (interpose "、" (map (fn [function] [:code function]) functions)))]))]]])

^{::clerk/visibility {:code :hide :result :hide}}
(def ^:private curriculum
  [[1 1 [["1.1" "柔性起重机 FEM–MBD 动力学与参数化数据库"
          "小车制动、主梁弯曲与吊载摆动。用拉丁超立方采样建立参数化数据库。"
          "Q235 三维拉伸 · 材料刚度与屈服尺度。"]
         ["1.2" "经典机器学习代理模型 · 线性回归、支持向量回归 (SVR)、高斯过程回归 (GPR) 与决策树"
          "用同一批有限元样本比较代理误差与高斯过程预测区间。"
          "厚度试验设计 (DOE) · 8 个解析估算工况，按厚度留组验证。独立云图为 Q235 三维拉伸。"]]]
   [1 2 [["1.3" "框架结构集成学习与物理引导特征工程（PG-FE）"
          "二维门式框架侧移。比较随机森林、XGBoost 与基于折外预测的堆叠集成，检验 FH³/(EI) 特征。"
          "SS304 十字双轴拉伸 · 核对两个方向的载荷与响应。"]
         ["1.4" "热传导-对流多场代理（MLP）与物理引导主动学习（PGAL）"
          "热输运边界层。按集成分歧与温度梯度选择下一批采样点。"
          "GH4169 热–结构耦合 · 定位高温度梯度区域。"]]]
   [1 3 [["1.5" "结构健康监测（SHM）与深度学习振动损伤识别"
          "用快速傅里叶变换 (FFT) 定位结构振动信号的模态主峰，再用时序卷积网络识别刚度损伤。"
          "SS304 循环棘轮（Chaboche 模型） · 比较应变漂移与滞回耗能。独立云图为 Q235 三维拉伸。"]
         ["1.6" "有限元网格图表示与消息传递图神经网络（MPNN / GNN）"
          "用杆件连接关系、荷载和约束构建结构图，检验局部消息聚合后的节点响应。"
          "Al-6061-T6 SENB 三点弯 · 对照裂尖局部加密与远场网格。"]]]
   [1 4 [["1.7" "物理信息神经网络（FEM-PINN）与反问题刚度反演"
          "用自动微分和动力平衡残差，从位移观测反演刚度退化比。"
          "MT2.0 与狗骨试样 · 比较 FIM、CRLB、D 最优性和条件数。独立云图为 MT2.0。"]
         ["1.8" "大模型多智能体有限元系统（MCP + EFI 布点 + 可靠度）"
          "串接规划、仿真、反演和布点，用一次可靠度法 (FORM) 估计可靠度并复核。"
          "贝叶斯许用值主动补测＋HSRC 混合迭代 · 比较停止条件。独立云图为 SS304 双轴拉伸。"]]]
   [2 1 [["2.1" "偏微分方程 (PDE) 的数学结构 · 有限差分 (FDM)、有限元弱形式 (FEM) 与 PINN 对照（上）"
          "区分稳态平衡、热扩散与波传播，从泊松方程强形式推导弱形式。"
          "Q235 三维拉伸 · 由边界力和虚位移理解虚功。"]]]
   [2 2 [["2.1" "偏微分方程 (PDE) 的数学结构 · 有限差分 (FDM)、有限元弱形式 (FEM) 与 PINN 对照（下）"
          "比较泊松方程离散与 PINN 约束，改变网格密度检查误差收敛。"
          "Q235 三维拉伸 · 对照反力–位移响应与整体平衡。"]]]
   [2 3 [["2.2" "经典 PINN 案例 · 伯格斯方程的非线性激波与参数反演"
          "从早期和晚期速度场观察陡峭波前，并用观测反演黏度。"
          "HSRC 混合迭代 · 读界面均方根误差 (RMS) 收敛历史。独立云图为 Q235 三维拉伸。"]
         ["2.3" "深度能量法（DEM）与混合深能法（mDEM）应力集中突破"
          "按最小势能求位移，增设应力输出，局部加密德洛内 (Delaunay) 三角网格，比较孔边应力峰值。"
          "MT2.0 缺口板 · 核对孔边与缺口的局部应力场。"]]]
   [2 4 [["2.4" "固结渗流弱形式发现、混合变量层流与因果加权 PINN"
          "一维孔压消散、层流速度–压力耦合与时间残差加权。"
          "GH4169 高温蠕变 · 寿命来自恒温恒应力分析，独立热力曲线的横轴为位移。"]
         ["2.5" "物理编码循环卷积网络 (PeRCNN) 与反应–扩散乘积块 (Π-Block)"
          "Gray–Scott 反应–扩散。用固定卷积与乘积块比较斑点、条纹和时间步长影响。"
          "35 MPa 临氢慢应变速率拉伸 · 比较空气与临氢伸长率。独立云图为 MT2.0。"]]]
   [2 5 [["2.6" "神经算子 (DeepONet) · 分支网络与主干网络的输出内积"
          "从载荷函数预测查询点响应，留出整条载荷函数验证泛化。"
          "Hill48 与冯·米塞斯屈服面 · 以整条轨迹验证算子。独立云图为 SS304 双轴拉伸。"]
         ["2.7" "Codex 多模型科研协作与量子计算入门（布洛赫球）"
          "用 Codex 协作复现基线，核验单量子比特门、归一性与双缝干涉。"
          "SS304 十字双轴拉伸 · 独立复核采样峰值与求解器汇总峰值。"]
         ["2.3" "深度能量法（DEM）与混合深能法（mDEM）应力集中突破（跨日复盘）"
          "加密德洛内三角网格的积分点后，复查孔边应力与本构一致性。"
          "MT2.0 缺口板 · 在相同几何、边界与载荷下逐点比较。"]]]
   [3 1 [["3.1" "混凝土抗压强度预测 · 正则化线性模型、K 近邻 (KNN) 与支持向量回归 (SVR)"
          "改变水灰比与龄期，在同一数据划分下比较模型并避免标准化数据泄漏。"
          "圆柱单轴受压 · 用初始截面积换算名义应力，作为计算流程示例。"]]]
   [3 2 [["3.2" "再生骨料混凝土 (RAC) · 6 种提升算法与堆叠集成对比"
          "改变再生骨料取代率，比较 AdaBoost、GBDT、XGBoost、LightGBM、CatBoost、HistGBDT 与异质集成。"
          "圆柱单轴受压 · 对照加载刚度变化。取代率效应需要配套的 RAC 试验。"]]]
   [3 3 [["3.3" "无损检测 (NDT) · 多层感知机 (MLP) 预测、特征贡献分析 (SHAP) 与 Optuna 贝叶斯调参"
          "结合回弹和超声波速预测强度，用 SHAP 分解单样本贡献，用 TPE 选择超参数。"
          "贝叶斯材料许用值 · 对照后验区间与下一次补测。独立云图为 SS304 双轴拉伸。"]]]
   [3 4 [["3.4" "雷达缺陷识别 (1D-CNN)、微观图像分析 (2D-CNN) 与水化热预测 (LSTM)"
          "用一维和二维卷积网络分别识别探地雷达回波缺陷和微观图像特征，用长短期记忆网络预测混凝土水化温度历史。"
          "GH4169 热–结构耦合 · 对照温度梯度。水化热预测需要混凝土温度时序。"]
         ["3.5" "混凝土弹性波动方程 PINN 与内部缺陷波速无损反演"
          "从传感器回波联合反演位移场与波速场，检查缺陷深度和波速的耦合。"
          "Al-6061-T6 SENB 三点弯 · 观察局部场。波速反演需要独立动态观测。"]]]])

^{::clerk/visibility {:code :hide}}
(clerk/html
 {::clerk/width :wide}
 [:section.fem-home.not-prose {:aria-labelledby "fem-matrix-heading"}
  [:h2#fem-matrix-heading "课程矩阵 · 13 天 / 20 个实验台"]
  [:p#fem-matrix-note.intro "日期按全课程累计，专题内日期单独标注。2.1 横跨专题二第 1–2 天，2.3 在第 3 天开始、第 5 天复盘，均按一个实验台计。"]
  [:div.matrix-scroll {:role "region" :aria-labelledby "fem-matrix-heading" :tab-index 0}
   (into
    [:table {:aria-describedby "fem-matrix-note"}
     [:thead
      (into [:tr] (for [heading ["实训日" "专题" "核心算法／实验台" "工程案例" "GMP-ISE 有限元算例与分析"]]
                    [:th {:scope "col"} heading]))]]
    (map-indexed
     (fn [day-index [topic local-day labs]]
       (into
        [:tbody]
        (map-indexed
         (fn [lab-index [lab-id algorithm engineering fea]]
           (into [:tr]
                 (concat
                  (when (zero? lab-index)
                    [[:th {:scope "rowgroup" :row-span (count labs)} (format "第 %02d 天" (inc day-index))]
                     [:td.matrix-topic {:row-span (count labs)}
                      (get-in topics [(dec topic) :label]) [:br] (str "第 " local-day " 天")]])
                  [[:td [:span.lab-id lab-id] [:strong algorithm]]
                   [:td engineering]
                   [:td fea]])))
         labs)))
     curriculum))]])

^{::clerk/visibility {:code :hide}}
(clerk/md
 "## 五种求解与协作范式

色阶是教学情境下的定性评分（1–5），可悬停查看假设。推理加速以同工况重新求解为基线，针对训练后的重复查询。数据效率衡量对标注样本的依赖。大模型多智能体的表现取决于调用的求解器或模型。")

^{::clerk/visibility {:code :hide}}
(let [dimensions ["准确性" "推理加速" "物理保真度" "数据效率"]
      paradigms [["经典有限元 (FEM)"
                  [[5 "网格收敛且材料、边界条件可信时，可作验证基准。"]
                   [1 "一次新工况通常要重新组装或求解。"]
                   [5 "由弱形式、离散空间与边界条件确定。"]
                   [5 "标准正问题无需标注样本，仍需输入材料和边界条件。"]]]
                 ["机器学习代理模型"
                  [[4 "同分布的留组测试可达到较高精度，外推需另行验证。"]
                   [5 "训练后前向查询通常适合大批量参数筛选。"]
                   [2 "普通监督代理没有显式平衡或边界约束。"]
                   [2 "需要覆盖目标工况的带标签样本。"]]]
                 ["物理信息网络 (PINN)"
                  [[3 "依赖配点、损失权重和优化收敛，陡峭梯度较难拟合。"]
                   [4 "拟合后可快速查询同一解场，新工况可能需要重训。"]
                   [4 "约束 PDE、初始与边界条件，仍需核验残差和局部场。"]
                   [4 "物理残差可补充稀疏观测，逆问题仍依赖可辨识数据。"]]]
                 ["神经算子 (DeepONet)"
                  [[4 "受训练函数族、传感点布置和查询域影响。"]
                   [5 "训练后可直接预测未见载荷函数对应的响应场。"]
                   [3 "标准 DeepONet 学习算子，物理约束需另行加入。"]
                   [2 "标准训练需要多组输入函数与对应解场。"]]]
                 ["大模型多智能体"
                  [[nil "取决于被调用模型的准确性与独立复核。"]
                   [nil "整体耗时由编排、工具调用和求解共同决定。"]
                   [nil "由求解器、模型约束与复核流程提供。"]
                   [nil "取决于下游模型与任务所需的输入数据。"]]]]
      data (vec
            (for [[method ratings] paradigms
                  [dimension [score note]] (map vector dimensions ratings)]
              {:method method :dimension dimension :score score
               :rating (if score (str score " / 5") "依任务")
               :label (if score (str score) "依任务")
               :note note}))]
  (v/vl-chart
   {:$schema "https://vega.github.io/schema/vega-lite/v5.json"
    :description "对比五种范式的准确性、推理加速、物理保真度与数据效率。"
    :width "container" :height {:step 46}
    :data {:values data}
    :encoding {:x {:field "dimension" :type "ordinal" :sort dimensions
                   :axis {:title nil :labelAngle 0 :orient "top"}}
               :y {:field "method" :type "ordinal" :sort (mapv first paradigms)
                   :axis {:title nil :labelLimit 175}}
               :tooltip [{:field "method" :title "范式"}
                         {:field "dimension" :title "比较维度"}
                         {:field "rating" :title "定性评分"}
                         {:field "note" :title "适用条件"}]}
    :layer [{:mark {:type "rect" :cornerRadius 5 :stroke "white" :strokeWidth 2}
             :encoding {:color {:condition {:test "isValid(datum.score)"
                                            :field "score" :type "quantitative"
                                            :scale {:domain [1 5]
                                                    :range ["#e4f1e9" "#17524b"]}
                                            :legend nil}
                                :value "#ebe6da"}}}
            {:mark {:type "text" :fontSize 13 :fontWeight "bold"}
             :encoding {:text {:field "label"}
                        :color {:condition {:test "datum.score >= 4" :value "#ffffff"}
                                :value "#183a35"}}}]
    :config {:view {:stroke nil}
             :axis {:labelColor "#183a35" :labelFontSize 11
                    :labelPadding 8 :domain false :ticks false}}}))

^{::clerk/visibility {:code :hide}}
(clerk/html
 {::clerk/width :wide}
 [:section.fem-home.not-prose {:aria-labelledby "fem-workflow-heading"}
  [:h2#fem-workflow-heading "课程使用方式与实训工作流"]
  (into
   [:ol.steps]
   (for [[title description]
         [["启动 GMP-ISE 桌面端与 MCP 服务"
           "打开本机桌面端与 MCP 服务，重新求值本页的连接检查。确认两项状态均在线后，可使用三维同步。"]
          ["求值 Clojure 算法或拖动交互滑块"
           "从核心库总览选择可用的公开函数，在 Clerk 笔记本或 REPL 中修改参数并求值。也可直接拖动实验滑块，记录载荷、位移和残差。"]
          ["一键切换对照组与真实有限元云图对比"
           "点击「切换对照组」重跑预设，再核对真实云图及响应曲线。比较前先对齐单位、载荷与边界条件。"]
          ["点击「同步桌面端三维视图」"
           "在算例验证卡或实机工作台同步所选算例和物理场，转到桌面端三维仿真视口查看联动结果。"]]]
     [:li [:div [:h3 title] [:p description]]]))])

^{::clerk/visibility {:code :hide}}
(v/quiz-card
 {:id "index-gmp-onboarding"
  :title "入门自测 · 从离线核验到三维联动"
  :question "试样表已经列出 6 组数据，但 MCP 服务离线。你应该怎样开始实训？"
  :options ["等待服务恢复后再打开任何专题。"
            "先用内置云图和曲线完成对照，待 MCP 与桌面桥接在线后再同步三维视图。"
            "拖动滑块后，直接把实验图上的峰值记为求解器汇总峰值。"
            "重复点击同步按钮来加载试样表。"]
  :answer-idx 1
  :explanation "课程数据包可在离线状态下读取。滑块用于实验对照，求解器汇总峰值来自试样数据。同步三维视图需要 MCP 服务和桌面桥接均在线。"})
