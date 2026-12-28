^{:nextjournal.clerk/visibility {:code :hide}}
(ns topic1-ai-fem
  (:require [nextjournal.clerk :as clerk]
            [fem-ai.algo.topic1 :as algo1]
            [fem-ai.gmp-mcp :as gmp]
            [fem-ai.viewers :as v]))

^{::clerk/visibility {:code :hide}}
(v/course-nav :topic1)

^{::clerk/visibility {:code :hide}}
(v/load-kernel-runtime! [1])

^{::clerk/visibility {:code :hide}}
(v/hero-banner
 {:badge "专题一 · FEM-AI × GMP-ISE"
  :title "从有限元正问题到可靠度决策"
  :subtitle "四天贯通参数化求解、代理建模、损伤识别与工程复核。每个实验都从力学假设出发，用可观测的量检验推断。"
  :stats [{:label "课程安排" :value "4 天"}
          {:label "交互实验" :value "8 项"}
          {:label "Clojure 数值练习" :value "6 项"}]})

;; 下方 Clojure 单元由 Clerk 求值。数值练习从 GMP-ISE 随课数据读取结果或材料参数，
;; 并在正文中列明补充的模型假设。实验面板的滑块用于浏览器内对照。

;; # Day 1 · 从瞬态力学到代理模型
;;
;; ## 1.1 柔性起重机的刚柔耦合
;;
;; 把主梁位移写成少数模态的叠加 $u_b(x,t)=\sum_j \phi_j(x)q_j(t)$。
;; 移动小车位于 $x_t$ 时，竖向反力 $P$ 在第 $j$ 阶模态上的广义力为 $\phi_j(x_t)P$。
;; 因此即便反力幅值相同，制动位置也会改变各模态的激发程度。
;;
;; $$
;; \begin{aligned}
;; \mathbf{M}\ddot{\mathbf{q}}+\mathbf{C}\dot{\mathbf{q}}+\mathbf{K}\mathbf{q}
;;     &= \boldsymbol{\phi}(x_t)P(t), \\
;; \ddot{\theta}+\frac{g}{L_c}\sin\theta &= -\frac{a_t}{L_c}\cos\theta.
;; \end{aligned}
;; $$
;;
;; 跨度为 $L_b$ 时，梁的弯曲时间尺度为 $L_b^2\sqrt{\rho A/(EI)}$，小角摆动周期约为
;; $2\pi\sqrt{L_c/g}$。单向耦合可将已知吊载轨迹作为梁的输入。双向模型还要把梁端运动传回
;; 吊载方程，并将吊载反力反馈给梁。细长梁的初始分析可用 Euler–Bernoulli 模型，
;; 厚梁或高阶模态则需检查剪切变形与转动惯量的影响。
;;
;; **数据库设计。** 先用时间步与模态数收敛检查确定基准，再用拉丁超立方覆盖质量、速度、
;; 刚度和索长。每条记录同时保存制动轨迹、峰值、发生时刻与静态基线，这样便能追溯动态放大和相位差。

^{::clerk/visibility {:code :hide}}
(v/interactive-lab
 {:id "1.1"
  :day "专题一 · Day 1 上午"
  :title "柔性起重机 FEM–MBD 动力学与参数化数据库"
  :kernel "crane_fem_mbd"
  :topic 1
  :animated? true
  :lead "小车制动会同时激发主梁弯曲和吊载摆动。用拉丁超立方抽取质量、速度、刚度和索长组合，记录峰值与发生时刻，才能区分静载挠度与瞬态放大。"
  :formula "\\begin{aligned} \\mathbf{M}\\ddot{\\mathbf{q}}+\\mathbf{C}\\dot{\\mathbf{q}}+\\mathbf{K}\\mathbf{q} &= \\boldsymbol{\\phi}(x_t)P(t) \\\\ \\ddot{\\theta}+\\frac{g}{L_c}\\sin\\theta &= -\\frac{a_t}{L_c}\\cos\\theta \\end{aligned}"
  :guide "切到重载组，再只改变索长。摆角峰值与挠度峰值是否同步？用周期 2π√(L_c/g) 解释相位差。"
  :syllabus ["FEM-AI 与机械系统动力学导论：刚体/柔性体/FEM–MBD 单双向耦合区别"
             "Clojure 数值计算、参数数据整理、Vega-Lite 可视化与自动化接口"
             "Euler–Bernoulli / Timoshenko 梁单元、质量/阻尼/刚度矩阵与瞬态时间积分"
             "参数化采样（Random Sampling / Latin Hypercube Sampling）与 CSV 数据库标准化"]
  :sliders [["吊重质量 m (t)" 5 45 1 20 40]
            ["小车运行速度 v (m/s)" 0.5 4.0 0.1 2.0 3.6]
            ["主梁弯曲刚度系数 EI" 0.4 2.2 0.05 1.0 0.55]
            ["吊索长度 L_c (m)" 2.0 10.0 0.1 5.0 8.5]]
  :code ";; Clojure · 1.1 柔性起重机 RK4 刚柔耦合求解
;; 对照 fem-ai.algo.topic1 · crane_fem_mbd
;; 简支梁保留两阶模态，竖向向上为正。吊索保持张紧。
(let [gravity 9.81
      payload-kg 20000.0
      rope-m 5.0
      span-m 24.0
      modal-mass-kg 30000.0
      modes [1 2]
      omega2 (mapv #(Math/pow (* 6.0 % %) 2) modes)
      damping (mapv #(* 2.0 0.025 (Math/sqrt %)) omega2)
      dt 0.005
      trolley (fn [t]
                (let [speed (* 2.0 (Math/exp (- t)))]
                  [(+ 8.0 (- 2.0 speed)) speed (- speed)]))
      wave-numbers (mapv #(* % (/ Math/PI span-m)) modes)]
  (letfn [(shape-values [x]
            (mapv #(Math/sin (* % x)) wave-numbers))
          (rhs [t [q1 q2 v1 v2 theta swing-rate]]
            (let [[x speed ax] (trolley t)
                  phi (shape-values x)
                  phi-x (mapv #(* % (Math/cos (* % x))) wave-numbers)
                  q [q1 q2]
                  qdot [v1 v2]
                  free-qdd (mapv (fn [d v k u] (- (+ (* d v) (* k u))))
                                 damping qdot omega2 q)
                  ;; 沿小车轨迹求支点竖向加速度，含移动取样项。
                  free-zdd (reduce +
                                    (map (fn [p px k u v a]
                                           (+ (* p a) (* 2.0 px speed v)
                                              (* (- (* px ax) (* k k p speed speed)) u)))
                                         phi phi-x wave-numbers q qdot free-qdd))
                  inverse-effective-mass (/ (reduce + (map * phi phi)) modal-mass-kg)
                  cosine (Math/cos theta)
                  sine (Math/sin theta)
                  free-tension (* payload-kg
                                  (+ (* (+ gravity free-zdd) cosine)
                                     (- (* ax sine)) (* rope-m swing-rate swing-rate)))
                  ;; 消去索张力与竖向支点加速度之间的代数耦合。
                  tension (/ free-tension (+ 1.0 (* payload-kg inverse-effective-mass cosine cosine)))
                  vertical-load (- (* tension cosine))
                  zdd (+ free-zdd (* inverse-effective-mass vertical-load))
                  [a1 a2] (mapv #(+ %1 (/ (* %2 vertical-load) modal-mass-kg))
                                free-qdd phi)
                  swing-accel (/ (- (+ (* (+ gravity zdd) sine) (* ax cosine))) rope-m)]
              [v1 v2 a1 a2 swing-rate swing-accel]))
          (shift [state rate h]
            (mapv #(+ %1 (* h %2)) state rate))
          (rk4 [[t state]]
            (let [half-step (/ dt 2.0)
                  k1 (rhs t state)
                  k2 (rhs (+ t half-step) (shift state k1 half-step))
                  k3 (rhs (+ t half-step) (shift state k2 half-step))
                  k4 (rhs (+ t dt) (shift state k3 dt))
                  rate (mapv #(/ (+ %1 (* 2.0 %2) (* 2.0 %3) %4) 6.0) k1 k2 k3 k4)]
              [(+ t dt) (shift state rate dt)]))
          (observe [[t [q1 q2 _ _ theta _]]]
            (let [[x] (trolley t)]
              {:time-s t
               :deflection-m (- (reduce + (map * (shape-values x) [q1 q2])))
               :swing-deg (Math/toDegrees theta)}))]
    (let [;; 初始模态位移取小车起点的静载平衡值。
          initial-q (mapv #(/ (* (- payload-kg) gravity %1) (* modal-mass-kg %2))
                          (shape-values (first (trolley 0.0))) omega2)
          samples (mapv observe (take 1601 (iterate rk4 [0.0 (into initial-q [0.0 0.0 0.0 0.0])])))]
      {:deflection-peak (apply max-key :deflection-m samples)
       :swing-peak (apply max-key #(Math/abs (double (:swing-deg %))) samples)
       :small-angle-period-s (* 2.0 Math/PI (Math/sqrt (/ rope-m gravity)))})))"})

^{::clerk/visibility {:code :hide}}
(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :tensile_q235_3d)]
  (v/fea-verification-card
   {:fea-key :tensile_q235_3d ; 视觉读本 fea_key: tensile_q235_3d
    :title "Q235 钢结构 3D 标准拉伸试样（GB/T 228.1）"
    :note "Q235 拉伸给出材料刚度与屈服尺度。代入梁模型前，还需要截面惯性矩和支承条件。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ## 1.2 从有限元样本学习响应面
;;
;; 线性基线给出带单位的斜率，决策树在叶节点内给出分段常值预测，SVR 用
;; $\varepsilon$ 不敏感带控制小误差的代价。零均值高斯过程用训练点间的协方差矩阵 $\mathbf{K}$ 和测试点与训练点
;; 的协方差向量 $\mathbf{k}_*$ 给出潜在响应的分布。
;;
;; $$
;; \begin{aligned}
;; \mu_* &= \mathbf{k}_*^{\mathsf{T}}(\mathbf{K}+\sigma_n^2\mathbf{I})^{-1}\mathbf{y}, \\
;; \sigma_*^2 &= k(x_*,x_*)-\mathbf{k}_*^{\mathsf{T}}(\mathbf{K}+\sigma_n^2\mathbf{I})^{-1}\mathbf{k}_*.
;; \end{aligned}
;; $$
;;
;; 计算时可通过 Cholesky 分解解线性方程。若预测的是含噪观测，方差还要加上 $\sigma_n^2$。
;; 先在同一工况划分上比较留出误差与区间覆盖率，再在感兴趣的外推方向留出整个厚度区间。
;; 短核长能贴合局部变化，但也可能把离散误差解释为材料响应。

^{::clerk/visibility {:code :hide}}
(v/interactive-lab
 {:id "1.2"
  :day "专题一 · Day 1 下午"
  :title "经典机器学习代理模型：Linear / SVR / GPR / 决策树"
  :kernel "ml_surrogates"
  :topic 1
  :animated? false
  :lead "同一批有限元样本可以训练多种代理。线性模型给出趋势，回归树按区间划分，SVR 与高斯过程借助核函数描述曲率。高斯过程还给出依赖核假设的预测不确定度。"
  :formula "\\begin{aligned} \\mu_* &= \\mathbf{k}_*^{\\mathsf{T}}(\\mathbf{K}+\\sigma_n^2\\mathbf{I})^{-1}\\mathbf{y} \\\\ \\sigma_*^2 &= k(x_*,x_*)-\\mathbf{k}_*^{\\mathsf{T}}(\\mathbf{K}+\\sigma_n^2\\mathbf{I})^{-1}\\mathbf{k}_* \\end{aligned}"
  :guide "在 GPR 与线性回归间切换。哪里偏差最大？若只能补算一个点，选置信带最宽处还是曲率最大处？"
  :syllabus ["多元线性回归（Linear Regression）参数相关性与非线性局限"
             "支持向量回归（SVR）：ε-不敏感间隔、支持向量、Linear/RBF 核与 C/ε/γ 调参"
             "高斯过程回归（GPR）：核矩阵求逆、预测均值与方差置信区间可视化"
             "决策树回归（Decision Tree）、Parity Plot、K-Fold 交叉验证、网格搜索与计算加速比"]
  :sliders [["FEM 训练样本数 N" 6 30 1 12 24]
            ["观测/离散噪声幅值" 0.0 3.0 0.1 0.8 2.2]
            ["RBF 核特征长度 ℓ" 0.08 0.55 0.01 0.22 0.1]
            ["代理模型 (0=GPR 1=SVR 2=Lin 3=Tree)" 0 3 1 0 2]]
  :code ";; Clojure · 1.2 OLS、岭回归与 RBF 高斯过程
;; 对照 fem-ai.algo.topic1 · ml_surrogates
(let [x-train [0.0 0.2 0.4 0.6 0.8 1.0]
      y-train (mapv #(+ (* 0.35 %) (Math/sin (* Math/PI %))) x-train)
      x-test [0.15 0.5 0.85 1.25]
      length-scale 0.25
      noise-variance 0.0025
      n (count x-train)]
  (letfn [(dot [a b] (reduce + 0.0 (map * a b)))
          (mean [xs] (/ (reduce + xs) (count xs)))
          (linear-predictor [ridge]
            (let [x-bar (mean x-train)
                  y-bar (mean y-train)
                  xc (mapv #(- % x-bar) x-train)
                  yc (mapv #(- % y-bar) y-train)
                  slope (/ (dot xc yc) (+ (dot xc xc) ridge))]
              ;; 中心化后只惩罚斜率，截距不正则化。
              (fn [x] (+ y-bar (* slope (- x x-bar))))))
          (rbf [a b]
            (let [distance (/ (- a b) length-scale)]
              (Math/exp (* -0.5 distance distance))))
          (cholesky [matrix]
            (reduce (fn [lower i]
                      (conj lower
                            (reduce (fn [row j]
                                      (let [other (if (= i j) row (lower j))
                                            remaining (- (get-in matrix [i j]) (dot row other))]
                                        (conj row (if (= i j)
                                                    (Math/sqrt remaining)
                                                    (/ remaining (other j))))))
                                    [] (range (inc i)))))
                    [] (range (count matrix))))
          (solve-lower [lower rhs]
            (reduce (fn [solution i]
                      (let [row (lower i)]
                        (conj solution (/ (- (rhs i) (dot row solution)) (row i)))))
                    [] (range (count rhs))))]
    (let [covariance (mapv (fn [i]
                             (mapv (fn [j] (+ (rbf (x-train i) (x-train j))
                                               (if (= i j) noise-variance 0.0)))
                                   (range n)))
                           (range n))
          lower (cholesky covariance)
          whitened-y (solve-lower lower y-train)
          ols (linear-predictor 0.0)
          ridge (linear-predictor 0.15)]
      (mapv (fn [x]
              (let [whitened-k (solve-lower lower (mapv #(rbf x %) x-train))]
                {:x x :ols (ols x) :ridge (ridge x)
                 :gp-mean (dot whitened-k whitened-y)
                 ;; 潜在响应的方差，若预测含噪观测还要加上噪声方差。
                 :gp-variance (max 0.0 (- (rbf x x) (dot whitened-k whitened-k)))}))
            x-test))))"})

^{::clerk/visibility {:code :hide}}
(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :tensile_q235_3d)]
  (v/fea-verification-card
   {:fea-key :tensile_q235_3d ; 视觉读本 fea_key: doe_thickness
    :title "Q235 钢结构 3D 标准拉伸试样（GB/T 228.1）"
    :note "厚度扫描来自 MCP 解析估算。将八个估算工况与下方独立拉伸算例区分开，验证时按厚度留出整组样本。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ### 数值练习 · 厚度 DOE 的回归与灵敏度
;;
;; 读取 GMP-ISE MCP 的 8 个解析估算点。若宽度 $b$ 和峰值应力 $\sigma_{\mathrm{peak}}$ 固定，
;; 则 $F_{\mathrm{peak}}\approx b\,t\,\sigma_{\mathrm{peak}}$。把记录中的厚度从 m 转为 mm，
;; 用带截距的最小二乘法拟合直线，并用首末点割线和 MCP 导出的灵敏度交叉检查。下式给出等价的中心化表达。
;;
;; $$
;; \widehat{\beta}_1=\frac{\sum_i(t_i-\bar{t})(F_i-\bar{F})}{\sum_i(t_i-\bar{t})^2},
;; \qquad \widehat{F}_i=\bar{F}+\widehat{\beta}_1(t_i-\bar{t}).
;; $$
;;
;; 解析扫描内的残差衡量回归对估算规律的复现程度。独立拉伸试样的材料与曲线可用于设计后续校核，
;; 但需要匹配几何、边界条件和载荷定义后才能比较峰值。

^{::clerk/visibility {:code :show :result :show}}
(def
  thickness-fit
  (let [{:keys [points force_sensitivity_kn_per_unit]} (:doe_thickness (gmp/load-bundle))
        samples (mapv (fn [{:keys [param_value estimated_peak_load_kn]}]
                        {:thickness_mm (* 1000.0 param_value)
                         :peak_kn estimated_peak_load_kn})
                      (sort-by :param_value points))
        thickness (mapv :thickness_mm samples)
        force (mapv :peak_kn samples)
        {:keys [intercept weights predict]} (algo1/fit-ols (mapv vector thickness) force)
        fitted (mapv #(assoc % :fit_kn (predict [(:thickness_mm %)])) samples)
        squared-errors (mapv (fn [{:keys [peak_kn fit_kn]}]
                               (let [error (- peak_kn fit_kn)]
                                 (* error error)))
                             fitted)]
    {:slope_kn_per_mm (first weights)
     :intercept_kn intercept
     :secant_kn_per_mm (/ (- (peek force) (first force))
                          (- (peek thickness) (first thickness)))
     :mcp_kn_per_mm (/ force_sensitivity_kn_per_unit 1000.0)
     :rmse_kn (Math/sqrt (/ (reduce + squared-errors) (count squared-errors)))
     :samples fitted}))

^{::clerk/visibility {:code :hide}}
(v/vl-chart
 {:title "厚度 DOE · MCP 估算点与 OLS 拟合"
  :height 240
  :data {:values (:samples thickness-fit)}
  :encoding {:x {:field "thickness_mm" :type "quantitative" :title "厚度 (mm)"
                 :scale {:zero false}}}
  :layer [{:mark {:type "line" :color "#126964"}
           :encoding {:y {:field "fit_kn" :type "quantitative" :title "峰值载荷 (kN)"}}}
          {:mark {:type "point" :filled true :size 70 :color "#c47d38"}
           :encoding {:y {:field "peak_kn" :type "quantitative" :title "峰值载荷 (kN)"}
                      :tooltip [{:field "thickness_mm" :title "厚度 (mm)"}
                                {:field "peak_kn" :title "MCP 估算 (kN)" :format ".3f"}
                                {:field "fit_kn" :title "回归 (kN)" :format ".3f"}]}}]})

^{::clerk/visibility {:code :hide}}
(v/quiz-card
 {:id "t1-d1"
  :title "Day 1 随堂自测"
  :question "保持材料与试样宽度不变，厚度 DOE 的回归残差接近零。要判断这条斜率能否用于缺口板，哪一步最有辨别力？"
  :options ["增加同一解析公式产生的采样点"
            "用不同厚度的缺口板独立求解，检查净截面与峰值力"
            "把厚度从 mm 改成 m 后重新拟合"
            "把同一工况的相邻载荷步随机分入训练集和验证集"]
  :answer-idx 1
  :explanation "固定宽度和峰值应力时，截面积与厚度成正比，解析估算自然接近线性。缺口会改变净截面与局部应力状态。独立工况能检验斜率是否仍然成立，而相邻载荷步共享同一试样与加载历史。"})

;; # Day 2 · 物理特征与采样决策
;;
;; ## 1.3 集成学习如何利用框架弯曲尺度
;;
;; 对单根悬臂柱，顶部横力产生的侧移是 $F_hH^3/(3EI)$。门式框架的柱梁连接改变弯矩分布，
;; 因此以 $F_hH^3/(EI_{\mathrm{col}})$ 作为量纲正确的侧移尺度，并保留跨度与相对刚度特征，
;; 供模型学习框架边界和拓扑的影响。
;;
;; $$
;; \phi_{\mathrm{phys}}=\frac{F_h H^3}{E I_{\mathrm{col}}},\qquad
;; \widehat{\delta}_{\mathrm{stack}}=g_{\mathrm{meta}}\!\left(\widehat{\delta}_{\mathrm{RF}},\widehat{\delta}_{\mathrm{XGB}}\right).
;; $$
;;
;; 随机森林通过重采样和特征子集减少树间相关性。梯度提升逐轮根据损失的梯度更新预测。
;; Stacking 先用折外预测建立元模型的训练表，再重训基学习器用于推断。
;; 固定同一组按几何分组的折，比较原始特征、原始加物理特征、仅物理特征三种方案。
;; 再留出较高层高，测试物理尺度能否改善外推。

^{::clerk/visibility {:code :hide}}
(v/interactive-lab
 {:id "1.3"
  :day "专题一 · Day 2 上午"
  :title "框架结构集成学习与物理引导特征工程（PG-FE）"
  :kernel "ensemble_pgfe"
  :topic 1
  :animated? false
  :lead "侧移尺度 FH³/(EI) 具有长度量纲。把它加入几何特征，可让树模型直接利用弯曲规律。Stacking 的第二层只用折外预测训练，避免把训练误差当作泛化能力。"
  :formula "\\begin{aligned} \\phi_{\\mathrm{phys}} &= \\frac{F_h H^3}{E I_{\\mathrm{col}}} \\\\ \\widehat{\\delta}_{\\mathrm{stack}} &= g_{\\mathrm{meta}}\\!\\left(\\widehat{\\delta}_{\\mathrm{RF}}(\\mathbf{x},\\phi_{\\mathrm{phys}}),\\,\\widehat{\\delta}_{\\mathrm{XGB}}(\\mathbf{x},\\phi_{\\mathrm{phys}})\\right) \\end{aligned}"
  :guide "固定样本量，开关物理特征。哪种模型的 RMSE 变化最大？将高度范围移到训练区间之外，结论会保持吗？"
  :syllabus ["二维门式框架有限元建模（梁柱单元、边界约束、静力推覆分析与 2000 组批量库）"
             "Bagging 与 Bootstrap 采样：Random Forest 回归原理、树深度与特征重要性"
             "Boosting 梯度提升：XGBoost 二阶泰勒展开、正则化与学习率控制"
             "Stacking（Base Learner + Meta Learner）与 Original / +Physics / Physics Only 特征消融"]
  :sliders [["框架跨度 L (m)" 3.0 9.0 0.2 6.0 8.0]
            ["框架层高 H (m)" 2.5 6.0 0.1 4.0 5.4]
            ["顶部水平推力 Fh (kN)" 20 220 5 100 180]
            ["启用物理引导特征 PG-FE (0=否 1=是)" 0 1 1 1 0]]
  :code ";; Clojure · 1.3 门式框架残差提升与平衡惩罚
;; 对照 fem-ai.algo.topic1 · ensemble_pgfe
(let [learning-rate 0.25
      penalty 1.0
      reference-stiffness 10000.0]
  (letfn [(sample [span height force]
            (let [ei-column 30000.0
                  ei-beam 20000.0
                  ratio (/ (* ei-beam height) (* ei-column span))
                  column-scale (/ ei-column (* height height height))
                  ;; 固结柱脚、对称侧移，消去梁柱节点转角得到侧向刚度。
                  stiffness (* column-scale (- 24.0 (/ 72.0 (+ 4.0 (* 6.0 ratio)))))]
              {:span span :height height :force force :stiffness stiffness
               :physics-scale (/ force column-scale)
               ;; 合成位移观测，叠加确定性测量扰动。
               :target (+ (/ force stiffness) (* 0.0004 (Math/sin force)))}))
          (stump-leaf [points]
            (let [gradient-sum (reduce + (map :negative-gradient points))
                  curvature-sum (reduce + (map :curvature points))
                  step (/ gradient-sum curvature-sum)]
              {:step step :gain (* gradient-sum step)}))
          (fit-stump [points features]
            (apply max-key :gain
                   (for [feature features
                         :let [ordered (sort-by feature points)]
                         [a b] (partition 2 1 (distinct (map feature ordered)))
                         :let [threshold (* 0.5 (+ a b))
                               [left right] (split-with #(<= (feature %) threshold) ordered)
                               l (stump-leaf left)
                               r (stump-leaf right)]]
                     {:predict (fn [point]
                                 (:step (if (<= (feature point) threshold) l r)))
                      :gain (+ (:gain l) (:gain r))})))
          (predict [base stumps point]
            (+ base (* learning-rate (reduce + (map #(% point) stumps)))))
          (imbalance [{:keys [stiffness force]} displacement]
            (- (* stiffness displacement) force))
          (train-and-test [training holdout features physics-weight]
            (let [base (/ (reduce + (map :target training)) (count training))
                  stumps (reduce
                          (fn [ensemble _]
                            (let [points
                                  (mapv (fn [{:keys [target stiffness] :as point}]
                                          (let [prediction (predict base ensemble point)
                                                slope (/ stiffness reference-stiffness)
                                                residual (/ (imbalance point prediction)
                                                            reference-stiffness)]
                                            ;; 损失为位移误差平方加 λ 倍归一化平衡残差平方。
                                            (assoc point
                                                   :negative-gradient (- target prediction
                                                                         (* physics-weight slope residual))
                                                   :curvature (+ 1.0 (* physics-weight slope slope)))))
                                        training)]
                              (conj ensemble (:predict (fit-stump points features)))))
                          [] (range 30))
                  predictions (mapv #(predict base stumps %) holdout)
                  rms (fn [xs] (Math/sqrt (/ (reduce + (map * xs xs)) (count xs))))]
              {:displacement-rmse-mm (* 1000.0 (rms (map - predictions (map :target holdout))))
               :equilibrium-rmse-kn (rms (map imbalance holdout predictions))}))]
    (let [training (vec (for [span [4.0 6.0 8.0]
                              height [3.0 4.0 5.0]
                              force [60.0 100.0 140.0]]
                          (sample span height force)))
          holdout (mapv (fn [[l h f]] (sample l h f))
                        [[5.0 3.5 80.0] [7.0 4.5 120.0] [6.0 5.3 110.0]])
          features [:span :height :force]
          guided (conj features :physics-scale)]
      {:baseline (train-and-test training holdout features 0.0)
       :physics-features (train-and-test training holdout guided 0.0)
       :physics-features-and-penalty (train-and-test training holdout guided penalty)})))"})

^{::clerk/visibility {:code :hide}}
(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :biaxial_3d)]
  (v/fea-verification-card
   {:fea-key :biaxial_3d ; 视觉读本 fea_key: biaxial_3d
    :title "ISO 16842 3D 十字双轴等双轴拉伸（SS304, β=1.0）"
    :note "双轴加载需要同时记录两个方向的响应。单一载荷标量不足以描述应力路径。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ## 1.4 热场代理与物理引导主动学习
;;
;; 对常物性的无源流体，用热扩散率 $\kappa$ 和速度 $\mathbf{v}$ 写出稳态输运方程。
;; 壁面可以指定温度，或用 $-k\partial_n T=h(T-T_\infty)$ 描述与环境的换热，
;; 其中 $k$ 是导热系数。
;;
;; $$
;; \begin{aligned}
;; \mathbf{v}\cdot\nabla T &= \kappa\nabla^2 T,\qquad \mathrm{Pe}=\frac{\lVert\mathbf{v}\rVert L}{\kappa}, \\
;; a_{\mathrm{PGAL}}(x) &= \frac{\sigma_{\mathrm{ens}}(x)}{\max\sigma_{\mathrm{ens}}}
;;   +\alpha\,\frac{\lVert\nabla T(x)\rVert}{\max\lVert\nabla T\rVert}.
;; \end{aligned}
;; $$
;;
;; 较大 Pe 下，边界层可能比主体区窄得多。用 MLP 回归工况和坐标到温度，利用多模型分歧和
;; 梯度定位下一批高价值样本。归一化应基于同一候选池，分母为零的项记为零。
;; 每轮添加有限元标签再重训，并在独立工况上同时跟踪温度误差和边界热流误差。
;; 采样若持续扎堆，可用最小间距保留全局覆盖。

^{::clerk/visibility {:code :hide}}
(v/interactive-lab
 {:id "1.4"
  :day "专题一 · Day 2 下午"
  :title "热传导-对流多场代理（MLP）与物理引导主动学习（PGAL）"
  :kernel "thermal_pgal"
  :topic 1
  :animated? false
  :lead "主动学习把下一次求解留给最有信息的工况。集成预测的分歧提示模型欠缺样本，温度梯度则标记边界层。两项归一化后，权重才有稳定含义。"
  :formula "\\begin{aligned} \\mathrm{Pe} &= \\frac{\\lVert\\mathbf{v}\\rVert L}{\\kappa} \\\\ a_{\\mathrm{PGAL}}(x) &= \\frac{\\sigma_{\\mathrm{ens}}(x)}{\\max \\sigma_{\\mathrm{ens}}} + \\alpha\\,\\frac{\\lVert\\nabla T(x)\\rVert}{\\max\\lVert\\nabla T\\rVert} \\end{aligned}"
  :guide "固定预算，逐渐增大梯度权重。新增点集中在哪里？如果高梯度区已经采得很密，会漏掉哪些区域？"
  :syllabus ["用 Clojure 自动化驱动热传导-对流多场求解器并整理批量温度场"
             "MLP 多层感知机温度场代理模型与 FEM 速度对比"
             "Active Learning（基于集成方差不确定性的在线闭环采样与重训）"
             "Physics-Guided Active Learning（PGAL）融合温度梯度/对流物理指标与 Codex 实验自动化"]
  :sliders [["对流佩克莱数 Pe" 0.2 8.0 0.1 2.8 6.5]
            ["有限元计算预算 N" 10 60 2 28 50]
            ["物理梯度引导权重 α" 0.0 1.0 0.05 0.75 0.0]]
  :code ";; Clojure · 1.4 二维热场松弛与物理引导采样
;; 对照 fem-ai.algo.topic1 · thermal_pgal
(let [nx 19
      ny 13
      dx (/ 1.0 (dec nx))
      dy (/ 1.0 (dec ny))
      diffusion-x (/ 1.0 (* dx dx))
      diffusion-y (/ 1.0 (* dy dy))
      pe 2.8
      alpha 0.75
      interior (vec (for [j (range 1 (dec ny)) i (range 1 (dec nx))] [j i]))
      initial (mapv (fn [j]
                      (assoc (vec (repeat nx 0.0)) 0
                             (if (< 0 j (dec ny)) (Math/sin (* Math/PI j dy)) 0.0)))
                    (range ny))]
  (letfn [(temperature [field j i] (get-in field [j i]))
          (relax [field pe]
            ;; 无量纲稳态方程 Pe·T_x = T_xx + T_yy，正向对流用一阶迎风。
            (let [advection (/ pe dx)
                  diagonal (+ (* 2.0 (+ diffusion-x diffusion-y)) advection)]
              (reduce (fn [next-field [j i]]
                        (let [west (temperature field j (dec i))
                              east (temperature field j (inc i))
                              south (temperature field (dec j) i)
                              north (temperature field (inc j) i)]
                          (assoc-in next-field [j i]
                                    (/ (+ (* diffusion-x (+ west east))
                                          (* diffusion-y (+ south north))
                                          (* advection west))
                                       diagonal))))
                      field interior)))
          (solve [pe]
            (nth (iterate #(relax % pe) initial) 900))
          (ensemble-mean [fields]
            (apply mapv
                   (fn [& rows]
                     (mapv #(/ % (count fields)) (apply mapv + rows)))
                   fields))
          (gradient [field [j i]]
            (Math/hypot (/ (- (temperature field j (inc i)) (temperature field j (dec i)))
                           (* 2.0 dx))
                        (/ (- (temperature field (inc j) i) (temperature field (dec j) i))
                           (* 2.0 dy))))
          (normalize [value maximum] (if (pos? maximum) (/ value maximum) 0.0))]
    (let [;; 用三种 Pe 的温度场模拟候选池上的集成预测。
          fields (mapv solve [(- pe 0.6) pe (+ pe 0.6)])
          mean-field (ensemble-mean fields)
          candidates (mapv (fn [[j i :as cell]]
                             (let [mean-t (temperature mean-field j i)
                                   differences (map #(- (temperature % j i) mean-t) fields)]
                               {:x (* dx i) :y (* dy j) :temperature mean-t
                                :spread (Math/sqrt (/ (reduce + (map * differences differences))
                                                      (count fields)))
                                :gradient (gradient mean-field cell)}))
                           interior)
          max-spread (apply max (map :spread candidates))
          max-gradient (apply max (map :gradient candidates))
          ranked (->> candidates
                      (map (fn [{:keys [spread gradient] :as candidate}]
                             (assoc candidate :score (+ (normalize spread max-spread)
                                                        (* alpha (normalize gradient max-gradient))))))
                      (sort-by :score >))]
      {:pe pe :gradient-weight alpha :next-samples (vec (take 3 ranked))})))"})

^{::clerk/visibility {:code :hide}}
(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :thermal_3d)]
  (v/fea-verification-card
   {:fea-key :thermal_3d ; 视觉读本 fea_key: thermal_3d
    :title "GH4169 高温合金 650°C 热-结构全耦合三维云图"
    :note "从热场中找出梯度较大的区域，思考如何布置新增采样点。载荷曲线反映热力耦合响应。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ### 数值练习 · A-Basis 增益与下一次补测
;;
;; 同样的预算问题也出现在材料补测。此处读取已归档的 Ti-6Al-4V 贝叶斯主动学习结果，
;; 对比先验、后验和下一候选试验。A-Basis 的工程含义是以 95% 置信度覆盖至少 99% 总体的单侧下限。
;; 在工具采用的正态近似中，容限因子 $k_A$ 随有效样本数变化。
;;
;; $$
;; \begin{aligned}
;; A &= \mu-k_A\sigma, \\
;; \Delta A &= (\mu_{\mathrm{post}}-\mu_{\mathrm{prior}})
;;   +\big[(\mu_{\mathrm{prior}}-A_{\mathrm{prior}})-(\mu_{\mathrm{post}}-A_{\mathrm{post}})\big].
;; \end{aligned}
;; $$
;;
;; 第二项量化容限扣减的收缩，合并了预测标准差与容限因子的变化。
;; 图按归档的期望信息分数排序，提示同时显示预计的 A-Basis 增益与成本效率。
;; 这些候选值是补测前的评分。获得观测后应重新更新后验和候选排序。

^{::clerk/visibility {:code :show :result :show}}
(def
  allowable-update
  (let [{:keys [material_id observed_count prior_mean_mpa posterior_mean_mpa
                prior_a_basis_mpa posterior_a_basis_mpa prior_std_mpa posterior_std_mpa
                allowable_gain_mpa candidate_experiments]} (:bayesian_al (gmp/load-bundle))
        gain (- posterior_a_basis_mpa prior_a_basis_mpa)
        mean-shift (- posterior_mean_mpa prior_mean_mpa)
        tolerance-shrink (- (- prior_mean_mpa prior_a_basis_mpa)
                            (- posterior_mean_mpa posterior_a_basis_mpa))
        ranked-tests (vec (sort-by :expected_info_gain > candidate_experiments))]
    {:material material_id
     :observations observed_count
     :prior_a_basis_mpa prior_a_basis_mpa
     :posterior_a_basis_mpa posterior_a_basis_mpa
     :gain_mpa gain
     :reported_gain_mpa allowable_gain_mpa
     :mean_shift_mpa mean-shift
     :tolerance_shrink_mpa tolerance-shrink
     :predictive_sd_reduction_pct (* 100.0 (- 1.0 (/ posterior_std_mpa prior_std_mpa)))
     :next_test (:condition (first ranked-tests))
     :candidates ranked-tests}))

^{::clerk/visibility {:code :hide}}
(v/vl-chart
 {:title "补测优先级 · GMP-ISE 期望信息分数"
  :height 180
  :data {:values (:candidates allowable-update)}
  :mark {:type "bar" :color "#126964"}
  :encoding {:y {:field "condition" :type "nominal" :title nil :sort "-x"
                 :axis {:labelLimit 235}}
             :x {:field "expected_info_gain" :type "quantitative" :title "期望信息分数"}
             :tooltip [{:field "condition" :title "候选试验"}
                       {:field "expected_info_gain" :title "期望信息分数"}
                       {:field "projected_a_basis_gain_mpa" :title "预计 A-Basis 增益 (MPa)"}
                       {:field "cost_efficiency" :title "成本效率"}]}})

^{::clerk/visibility {:code :hide}}
(v/quiz-card
 {:id "t1-d2"
  :title "Day 2 随堂自测"
  :question "高 Pe 算例的壁面边界层样本已十分密集，核心流区仍有显著的集成分歧。下一轮怎样使用同样的求解预算？"
  :options ["继续增加温度梯度项的权重"
            "按温度最大值排序取样"
            "先把全部候选都重复求解一遍"
            "降低梯度权重并保留样本间距，在独立工况复查热流和温度"]
  :answer-idx 3
  :explanation "梯度表征温度变化的快慢，集成分歧表征模型对候选工况的一致程度。高梯度区已有密集标签时，新增样本更可能通过探索核心流区降低盲区误差。独立热流验证可以检查边界层精度是否保持。"})

;; # Day 3 · 从振动观测到网格推断
;;
;; ## 1.5 结构健康监测中的频率与时序特征
;;
;; 在线性模态分析中，质量与刚度确定频率；小幅刚度扰动的影响由模态应变能加权。
;; 用 $\Delta K=K_{\mathrm{damaged}}-K_0$、质量不变以及未损模态 $\phi_1$，有
;;
;; $$
;; K_0\phi_1=\omega_{1,0}^2 M\phi_1,\qquad
;; \frac{\Delta f_1}{f_{1,0}}\simeq
;; \frac{1}{2}\frac{\phi_1^{\mathsf{T}}\Delta K\phi_1}{\phi_1^{\mathsf{T}}K_0\phi_1}.
;; $$
;;
;; 用加速度窗的 FFT 提取峰值时，频率栅格间距约为 $1/T_{\mathrm{window}}$。窗太短时，轻微损伤的
;; 峰移可能落在一个频率栅格内。TCN 通过按扩张间隔读取历史数据扩大感受野。
;; 实验中 $d$ 是局部刚度损失比例，卷积核包含 $K$ 个权重，$s$ 是相邻采样点之间的扩张间隔。
;; 比较 TCN、CNN 与循环模型时，从同一条振动记录切出的重叠窗应整体分配到同一个数据集。
;; 混淆矩阵应同时涵盖噪声、载荷与支承变化，以检查模型是否把工况漂移误判成损伤。

^{::clerk/visibility {:code :hide}}
(v/interactive-lab
 {:id "1.5"
  :day "专题一 · Day 3 上午"
  :title "结构健康监测（SHM）与深度学习振动损伤识别"
  :kernel "shm_deep_learning"
  :topic 1
  :animated? true
  :lead "刚度降低会改变模态频率。FFT 能定位主峰，时序网络则从多通道记录中识别损伤。扩张因果卷积用间隔采样扩大感受野，同时避免读入未来信号。"
  :formula "\\begin{aligned} f_1(d) &= f_{1,0}\\sqrt{1-0.72\\,d} \\\\ y[t] &= \\sum_{k=0}^{K-1} w_k\\,x[t-sk] \\end{aligned}"
  :guide "增加损伤比并观察频谱主峰。再提高噪声，对比 RNN 和 TCN 的混淆矩阵，哪两类最容易混淆？"
  :syllabus ["结构动力学方程、Rayleigh 阻尼、Newmark 瞬态积分与 4 测点加速度时间序列生成"
             "FFT 频谱特征提取、滑动窗口分割（Window Size / Stride）与工况级数据划分"
             "1D-CNN、RNN、LSTM（三门控）、GRU（二门控）与 TCN（因果/扩张卷积+残差块）"
             "Accuracy、Precision、Recall、F1-Score 与 4×4 Confusion Matrix 多工况抗噪评测"]
  :sliders [["局部刚度损伤 100d (%)" 0 55 1 24 45]
            ["加速度传感器噪声幅值" 0.0 0.3 0.01 0.06 0.22]
            ["分类模型 (0=1D-CNN 1=RNN 2=LSTM 3=GRU 4=TCN)" 0 4 1 4 1]]
  :code ";; Clojure · 1.5 振动 DFT 频谱、因果 1D-CNN 与 LSTM
;; 对照 fem-ai.algo.topic1 · shm_deep_learning
(let [sample-rate 128.0
      n 128
      signal (mapv (fn [i]
                     (let [t (/ i sample-rate)]
                       (+ (Math/sin (* 2.0 Math/PI 9.0 t))
                          (* 0.25 (Math/sin (* 2.0 Math/PI 21.0 t))))))
                   (range n))
      kernel [0.6 -0.4 0.2]
      dilation 2]
  (letfn [(dft-bin [k]
            (let [[real imag] (reduce (fn [[re im] i]
                                        (let [phase (/ (* 2.0 Math/PI k i) n)
                                              x (signal i)]
                                          [(+ re (* x (Math/cos phase)))
                                           (- im (* x (Math/sin phase)))]))
                                      [0.0 0.0] (range n))
                  scale (if (or (zero? k) (= (* 2 k) n)) 1.0 2.0)]
              {:frequency-hz (/ (* k sample-rate) n)
               :magnitude (/ (* scale (Math/hypot real imag)) n)}))
          (conv-relu [t]
            (max 0.0
                 (reduce-kv (fn [sum lag weight]
                              (+ sum (* weight (get signal (- t (* dilation lag)) 0.0))))
                            0.0 kernel)))
          (sigmoid [x] (/ 1.0 (+ 1.0 (Math/exp (- x)))))
          (lstm-step [[h c] x]
            ;; 单通道、单隐藏单元，四组固定权重用于演示一次前向更新。
            (let [input-gate (sigmoid (+ (* 0.8 x) (* 0.2 h)))
                  forget-gate (sigmoid (+ 1.0 (* -0.2 x) (* 0.1 h)))
                  output-gate (sigmoid (+ (* 0.4 x) (* 0.3 h)))
                  candidate (Math/tanh (+ (* 0.9 x) (* 0.4 h)))
                  next-c (+ (* forget-gate c) (* input-gate candidate))]
              [(* output-gate (Math/tanh next-c)) next-c]))]
    (let [spectrum (mapv dft-bin (range (inc (quot n 2))))
          cnn (mapv conv-relu (range n))
          [h c] (reduce lstm-step [0.0 0.0] cnn)]
      {:spectrum spectrum
       :dominant-bin (apply max-key :magnitude (subvec spectrum 1))
       :cnn-first-samples (subvec cnn 0 8)
       :lstm-final {:hidden h :cell c}})))"})

^{::clerk/visibility {:code :hide}}
(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :tensile_q235_3d)]
  (v/fea-verification-card
   {:fea-key :tensile_q235_3d ; 视觉读本 fea_key: chaboche
    :title "Q235 钢结构 3D 标准拉伸试样（GB/T 228.1）"
    :note "对比循环应变漂移与滞回耗能。将循环数据用于损伤识别时，训练集和测试集应按试件划分。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ### 数值练习 · 悬臂梁裂损位置与频移
;;
;; 使用 Q235 拉伸记录的弹性模量，设教学梁长 1.2 m、截面宽 40 mm、高 12 mm，
;; 密度取 $7850\,\mathrm{kg/m^3}$。将裂损简化为一段长 $0.1L$ 的局部 $EI$ 损失，质量保持不变。
;; 以完整悬臂梁一阶振型为试函数，按曲率平方的中点积分得到损伤区模态能量占比 $\eta_D$。
;;
;; $$
;; \begin{aligned}
;; f_{1,0} &= \frac{1.875104^2}{2\pi L^2}\sqrt{\frac{EI}{\rho A}}, \\
;; \eta_D &= \frac{\int_D(\phi_1'')^2\,dx}{\int_0^L(\phi_1'')^2\,dx},\qquad
;; f_1(d)\approx f_{1,0}\sqrt{1-d\eta_D}.
;; \end{aligned}
;; $$
;;
;; 固定端附近通常包含较多一阶弯曲应变能。比较同样的局部刚度损失位于梁根和梁尖的情形。
;; 该 Rayleigh 估计冻结了完整振型，适于解释小扰动。裂缝开闭、明显振型变化和几何非线性需另行求解。

^{::clerk/visibility {:code :show :result :show}}
(def
  cantilever-modes
  (let [modulus-pa (* 1e9 (get-in (gmp/load-bundle) [:tensile_q235_3d :youngs_modulus_gpa]))
        length-m 1.2
        width-m 0.040
        height-m 0.012
        density 7850.0
        area (* width-m height-m)
        inertia (/ (* width-m (Math/pow height-m 3)) 12.0)
        [intact-hz] (algo1/cantilever-modal-freqs modulus-pa inertia density area length-m 1)
        ;; 一阶特征根用于下方的振型曲率积分。
        root 1.8751040687
        shape-factor (/ (+ (Math/cosh root) (Math/cos root))
                        (+ (Math/sinh root) (Math/sin root)))
        intervals 400
        curvature-squared
        (mapv (fn [i]
                (let [x (* root (/ (+ i 0.5) intervals))
                      curvature (- (+ (Math/cosh x) (Math/cos x))
                                   (* shape-factor (+ (Math/sinh x) (Math/sin x))))]
                  (* curvature curvature)))
              (range intervals))
        total-energy (reduce + curvature-squared)
        band-samples (quot intervals 10)
        bands [{:site "梁根 0–10%L" :eta (/ (reduce + (take band-samples curvature-squared))
                                            total-energy)}
               {:site "梁尖 90–100%L" :eta (/ (reduce + (take-last band-samples curvature-squared))
                                              total-energy)}]]
    {:intact_hz intact-hz
     :energy_fractions bands
     :sweep (vec (for [{:keys [site eta]} bands
                       damage-pct (range 0 51 5)
                       :let [damaged-hz (* intact-hz (Math/sqrt (- 1.0 (* eta (/ damage-pct 100.0)))))]]
                   {:site site
                    :damage_pct damage-pct
                    :frequency_hz damaged-hz
                    :shift_hz (- damaged-hz intact-hz)}))}))

^{::clerk/visibility {:code :hide}}
(v/vl-chart
 {:title "相同局部 EI 损失 · 一阶频率对裂损位置的敏感性"
  :height 215
  :data {:values (:sweep cantilever-modes)}
  :mark {:type "line" :point true}
  :encoding {:x {:field "damage_pct" :type "quantitative" :title "受损区 EI 损失 (%)"}
             :y {:field "shift_hz" :type "quantitative" :title "相对完整梁的频移 (Hz)"}
             :color {:field "site" :type "nominal" :title "裂损位置"}
             :tooltip [{:field "site" :title "裂损位置"}
                       {:field "damage_pct" :title "局部 EI 损失 (%)"}
                       {:field "frequency_hz" :title "一阶频率 (Hz)" :format ".4f"}
                       {:field "shift_hz" :title "频移 (Hz)" :format ".4f"}]}})

;; ## 1.6 有限元组装与网格消息传递
;;
;; 二维杆的方向余弦为 $c$ 和 $s$，将其四个端点自由度投影到轴向，得到伸长量
;; $\delta_e=\mathbf{b}_e^{\mathsf{T}}\mathbf{u}_e$。全局组装按自由度编号累加各局部矩阵。
;;
;; $$
;; \mathbf{b}_e=[-c,-s,c,s]^{\mathsf{T}},\qquad
;; k_e=\frac{EA}{L_e}\mathbf{b}_e\mathbf{b}_e^{\mathsf{T}},\qquad
;; N_e=\frac{EA}{L_e}\mathbf{b}_e^{\mathsf{T}}\mathbf{u}_e.
;; $$
;;
;; MPNN 可用单元长度、方向及 $EA/L_e$ 构造边特征，用荷载和约束掩码构造节点特征。
;; 一次消息传播只能直接访问相邻节点，多跳才可能把支承信息传到跨中。
;; 对 GNN 输出先强制施加位移边界，再检查自由自由度残差
;; $\lVert(K\widehat{\mathbf{u}}-\mathbf{F})_f\rVert$ 和总反力平衡。
;; 更换网格拓扑或材料区间后，要重新检查这些量与预测误差。

^{::clerk/visibility {:code :hide}}
(v/interactive-lab
 {:id "1.6"
  :day "专题一 · Day 3 下午"
  :title "有限元网格图表示与消息传递图神经网络（MPNN / GNN）"
  :kernel "gnn_truss"
  :topic 1
  :animated? true
  :lead "把杆件看成边，把位移、荷载和约束看成节点特征。每层消息传递扩大一跳感受野，但局部聚合本身并不保证全局力平衡。"
  :formula "\\begin{aligned} \\mathbf{m}_{j\\to i} &= \\phi_e\\!\\left(\\mathbf{h}_j,\\mathbf{h}_i,\\mathbf{e}_{ji}\\right) \\\\ \\mathbf{h}_i' &= \\phi_v\\!\\left(\\mathbf{h}_i,\\sum_{j\\in\\mathcal{N}(i)}\\mathbf{m}_{j\\to i}\\right) \\end{aligned}"
  :guide "从一跳增至四跳，跨中预测何时接近有限元解？改变桁架跨度后，应怎样检查支座信息能否传到跨中？"
  :syllabus ["有限元网格（Nodes/Elements/BCs/Loads）向图结构（Node Features & Edge Features）的无损映射"
             "Message Passing 三步机制：Message Function → Aggregation → Node Update"
             "GCN 与 MPNN 架构差异、多层感受野与物理平衡约束损失"
             "新材料参数 E、新截面积 A 及跨拓扑工况下的插值与外推泛化能力评估"]
  :sliders [["跨中节点荷载 F (kN)" 20 260 5 120 220]
            ["杆件弹性模量 E (GPa)" 70 260 1 206 72]
            ["GNN 消息传递层数 (Hops)" 1 4 1 3 1]]
  :code ";; Clojure · 1.6 二维桁架刚度组装与 MPNN 消息传递
;; 对照 fem-ai.algo.topic1 · gnn_truss
(let [nodes [[0.0 0.0] [4.0 0.0] [2.0 2.0]]
      connections [[0 1] [0 2] [1 2]]
      modulus-pa 206e9
      area-m2 0.002
      fixed #{0 1 3}
      load [0.0 0.0 0.0 0.0 0.0 -120000.0]
      ndof (count load)
      zero-state (vec (repeat ndof 0.0))]
  (letfn [(dot [a b] (reduce + (map * a b)))
          (element [[i j]]
            (let [[dx dy] (mapv - (nodes j) (nodes i))
                  length (Math/hypot dx dy)
                  c (/ dx length)
                  s (/ dy length)]
              {:dofs [(* 2 i) (inc (* 2 i)) (* 2 j) (inc (* 2 j))]
               :axis [(- c) (- s) c s]
               :axial-stiffness (/ (* modulus-pa area-m2) length)}))
          (assemble [matrix {:keys [dofs axis axial-stiffness]}]
            (reduce (fn [acc [a b]]
                      (update-in acc [(dofs a) (dofs b)] +
                                 (* axial-stiffness (axis a) (axis b))))
                    matrix (for [a (range 4) b (range 4)] [a b])))
          (edge-message [displacement {:keys [dofs axis axial-stiffness]}]
            ;; 两端位移投影为杆件伸长，再投回各端节点，得到内力消息。
            (let [axial-force (* axial-stiffness (dot axis (map displacement dofs)))]
              (mapv vector dofs (map #(* axial-force %) axis))))
          (aggregate [elements displacement]
            (reduce (fn [sum [dof force]] (update sum dof + force))
                    zero-state (mapcat #(edge-message displacement %) elements)))
          (node-update [stiffness displacement internal-force]
            ;; 共享更新规则为阻尼 Jacobi，更新后满足支座约束。
            (mapv (fn [dof u applied internal]
                    (if (fixed dof)
                      0.0
                      (+ u (* 0.65 (/ (- applied internal) (get-in stiffness [dof dof]))))))
                  (range ndof) displacement load internal-force))]
    (let [elements (mapv element connections)
          stiffness (reduce assemble (vec (repeat ndof zero-state)) elements)
          layer (fn [state] (node-update stiffness state (aggregate elements state)))
          displacement (nth (iterate layer zero-state) 3)
          edge-forces (aggregate elements displacement)
          matrix-forces (mapv #(dot % displacement) stiffness)
          free (remove fixed (range ndof))]
      {:global-stiffness-n-per-m stiffness
       :node-displacements-mm (mapv #(mapv (fn [u] (* 1000.0 u)) %) (partition 2 displacement))
       :max-assembly-error-n (apply max (map #(Math/abs (double %)) (map - edge-forces matrix-forces)))
       :max-free-residual-n (apply max (map #(Math/abs (- (edge-forces %) (load %))) free))})))"})

^{::clerk/visibility {:code :hide}}
(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :senb_fracture)]
  (v/fea-verification-card
   {:fea-key :senb_fracture ; 视觉读本 fea_key: senb_fracture
    :title "Al-6061-T6 ASTM E1820 SENB 三点弯裂尖断裂云图"
    :note "观察裂尖附近网格与远场的尺度差异。图网络应同时编码边长和单元连接关系。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ### 数值练习 · 三杆桁架的全局组装与轴力
;;
;; 取节点 A(0,0)、B(4,0)、C(2,2)，坐标单位为 m。A 为铰支座，B 为竖向滚动支座，
;; C 受 120 kN 竖向向下载荷。用 Q235 拉伸记录的弹性模量，假设三杆面积均为 $0.002\,\mathrm{m^2}$。
;; 求解器将三个约束位移置零后解 $K_{ff}u_f=F_f$，返回节点位移、杆件轴力与反力。轴力正为拉、负为压。
;; 为核对求解结果，按上式独立组装全局刚度矩阵，代入位移后检查自由自由度上的最大残差。

^{::clerk/visibility {:code :show :result :show}}
(def
  truss-solution
  (let [nodes [[0.0 0.0] [4.0 0.0] [2.0 2.0]]
        connections [["AB" 0 1] ["AC" 0 2] ["BC" 1 2]]
        modulus-pa (* 1e9 (get-in (gmp/load-bundle) [:tensile_q235_3d :youngs_modulus_gpa]))
        area 0.002
        loads [[0.0 0.0] [0.0 0.0] [0.0 -120000.0]]
        fixed [[0 0] [0 1] [1 1]]
        members (mapv (fn [[_ i j]] [i j modulus-pa area]) connections)
        {:keys [displacements axial-forces reactions]}
        (algo1/solve-2d-truss-fem {:nodes nodes :members members :loads loads :fixed fixed})
        ;; 独立组装 K，按节点的 x、y 顺序排列自由度。
        elements (mapv (fn [[_ i j]]
                         (let [[xi yi] (nodes i)
                               [xj yj] (nodes j)
                               dx (- xj xi)
                               dy (- yj yi)
                               length (Math/hypot dx dy)
                               c (/ dx length)
                               s (/ dy length)]
                           {:dofs [(* 2 i) (inc (* 2 i)) (* 2 j) (inc (* 2 j))]
                            :axis [(- c) (- s) c s]
                            :ea_over_l (/ (* modulus-pa area) length)}))
                       connections)
        stiffness (reduce (fn [matrix {:keys [dofs axis ea_over_l]}]
                            (reduce (fn [assembled [i j]]
                                      (update-in assembled [(dofs i) (dofs j)] +
                                                 (* ea_over_l (axis i) (axis j))))
                                    matrix
                                    (for [i (range 4) j (range 4)] [i j])))
                          (vec (repeat 6 (vec (repeat 6 0.0))))
                          elements)
        displacement (mapcat identity displacements)
        residual (mapv (fn [row f] (- (reduce + (map * row displacement)) f))
                       stiffness (mapcat identity loads))
        constrained (set (map (fn [[node axis]] (+ (* 2 node) axis)) fixed))
        free (remove constrained (range (count residual)))]
    {:global_stiffness_n_per_m stiffness
     :node_displacements_mm (mapv (fn [pair] (mapv #(* 1000.0 %) pair)) displacements)
     :support_reactions_kn (zipmap [:A_x :A_y :B_y] (map #(/ (get-in reactions %) 1000.0) fixed))
     :max_free_residual_n (apply max (map #(abs (residual %)) free))
     :member_forces
     (mapv (fn [[label] force-n]
             {:member label :axial_kn (/ force-n 1000.0)
              :state (if (neg? force-n) "受压" "受拉")})
           connections axial-forces)}))

^{::clerk/visibility {:code :hide}}
(v/vl-chart
 {:title "三杆桁架 · 轴力符号与大小"
  :height 200
  :data {:values (:member_forces truss-solution)}
  :mark {:type "bar" :size 43}
  :encoding {:x {:field "member" :type "nominal" :title "杆件"}
             :y {:field "axial_kn" :type "quantitative" :title "轴力 (kN)，拉为正"}
             :color {:field "state" :type "nominal" :title "受力状态"
                     :scale {:domain ["受压" "受拉"] :range ["#b77236" "#126964"]}}
             :tooltip [{:field "member" :title "杆件"}
                       {:field "axial_kn" :title "轴力 (kN)" :format ".2f"}
                       {:field "state" :title "状态"}]}})

^{::clerk/visibility {:code :hide}}
(v/quiz-card
 {:id "t1-d3"
  :title "Day 3 随堂自测"
  :question "同样的窄损伤带位于梁尖时，一阶频率几乎不动。哪项测量最适合进一步检验该处损伤？"
  :options ["提高记录的一阶峰值幅度"
            "仅重复测量完整梁的一阶峰值"
            "选取在该区域有较大曲率的可测高阶模态，或增加局部应变观测"
            "缩短 FFT 窗以提高频率分辨率"]
  :answer-idx 2
  :explanation "弯曲刚度扰动按曲率平方加权，而自由端的弯矩为零。一阶频率对此处的窄损伤带灵敏度低。应根据候选模态在受损带内的应变能选频带，并检查传感器位置能否观测选出的模态。"})

;; # Day 4 · 从可辨识性到风险
;;
;; ## 1.7 用 FEM–PINN 反演刚度退化
;;
;; 一自由度自由振动中，损伤比 $d$ 将刚度从 $k$ 降至 $k(1-d)$。用可微网络 $u_\theta(t)$
;; 表示位移，将 $d$ 与网络权重联合求解。可用 $d=\operatorname{sigmoid}(z)$ 将它限制在物理区间。
;; 受迫振动需在残差中扣除已知的外力 $F(t)$。初值损失应同时约束位移和速度。
;;
;; $$
;; \begin{aligned}
;; r_{\theta,d}(t) &= m\ddot{u}_{\theta}+c\dot{u}_{\theta}+k(1-d)u_{\theta}-F(t), \\
;; \mathcal{L} &= \mathcal{L}_{\mathrm{data}}+\lambda_{\mathrm{phys}}\left\langle r_{\theta,d}^2\right\rangle
;;   +\mathcal{L}_{\mathrm{IC}}.
;; \end{aligned}
;; $$
;;
;; 当观测网络与 $d$ 分离且 $\lambda_{\mathrm{phys}}=0$ 时，数据项不会给 $d$ 提供梯度。
;; 恢复物理权重也需要足够激励。若质量、初值和刚度同时未知，单次自由振动往往主要约束
;; 刚度质量比。可加入已知荷载、独立质量测量或更多观测通道，并按各项量纲与噪声尺度归一化残差。

^{::clerk/visibility {:code :hide}}
(v/interactive-lab
 {:id "1.7"
  :day "专题一 · Day 4 上午"
  :title "物理信息神经网络（FEM-PINN）与反问题刚度反演"
  :kernel "fem_pinn_inverse"
  :topic 1
  :animated? true
  :lead "损伤反演同时估计位移函数和刚度退化比。自动微分给出速度与加速度，动力平衡残差把未知参数与测量数据联系起来。只有位移拟合良好仍可能无法识别刚度。"
  :formula "\\begin{aligned} r_{\\theta,d}(t) &= m\\ddot{u}_{\\theta}+c\\dot{u}_{\\theta}+k(1-d)u_{\\theta} \\\\ \\mathcal{L} &= \\mathcal{L}_{\\mathrm{data}}+\\lambda_{\\mathrm{phys}}\\left\\langle r_{\\theta,d}^2\\right\\rangle+\\mathcal{L}_{\\mathrm{IC}} \\end{aligned}"
  :guide "将物理权重调到零，损伤参数还有梯度吗？恢复权重后分别比较观测区与外推区的误差。"
  :syllabus ["数据驱动神经网络与 PINNs 的本质差异：自动微分构建高阶导数物理残差"
             "FEM 与 PINN 的三种结合模式：数据融合、离散物理约束、可训练参数反演"
             "Forward FEM-PINN 结构动力位移/速度/加速度同步预测与外推验证"
             "Inverse PINN：将局部刚度退化比设为可训练参数并用梯度联合反演"]
  :sliders [["结构真实损伤比 d" 0.05 0.55 0.01 0.3 0.48]
            ["物理方程损失权重 λ_phys" 0.0 2.0 0.05 1.0 0.0]
            ["传感器观测噪声 σ" 0.0 0.25 0.01 0.08 0.2]]
  :code ";; Clojure · 1.7 配点 PDE 残差与弹性模量反演
;; 对照 fem-ai.algo.topic1 · fem_pinn_inverse
(let [;; 单位长度等截面轴杆。坐标、位移、体力和模量均已无量纲化。
      ;; 两端固定，方程为 −E·u″(x) = b(x)。
      observations [[0.2 0.0118] [0.5 0.0200] [0.8 0.0118]]
      collocation (mapv #(/ % 20.0) (range 1 20))
      physics-weight 1.0
      initial-e 0.6
      modulus-scale-gpa 200.0]
  (letfn [(basis [x] (Math/sin (* Math/PI x)))
          (mean [xs] (/ (reduce + xs) (count xs)))]
    (let [;; 单个正弦单元满足两端位移条件，先用观测拟合输出权重。
          features (mapv (comp basis first) observations)
          measured (mapv second observations)
          amplitude (/ (reduce + (map * features measured))
                       (reduce + (map * features features)))
          ;; 解析求二阶导。已知体力对应教学真值 E = 1。
          force (fn [x] (* 0.02 Math/PI Math/PI (basis x)))
          sensitivity (mapv #(* amplitude Math/PI Math/PI (basis %)) collocation)
          forcing (mapv force collocation)
          residuals (fn [e] (mapv #(- (* e %1) %2) sensitivity forcing))
          loss (fn [e]
                 (let [r (residuals e)]
                   (* physics-weight (mean (map * r r)))))
          gradient (* 2.0 physics-weight
                      (mean (map * (residuals initial-e) sensitivity)))
          next-e (max 1e-6 (- initial-e (* 10.0 gradient)))]
      {:initial-modulus-gpa (* modulus-scale-gpa initial-e)
       :updated-modulus-gpa (* modulus-scale-gpa next-e)
       :gradient-wrt-scaled-modulus gradient
       :collocation-residuals (residuals next-e)
       :physics-loss-before (loss initial-e)
       :physics-loss-after (loss next-e)})))"})

^{::clerk/visibility {:code :hide}}
(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :mt20_notch)]
  (v/fea-verification-card
   {:fea-key :mt20_notch ; 视觉读本 fea_key: identifiability
    :title "MT2.0 非对称双缺口+圆孔异形试样（多轴应力集中）"
    :note "比较两种试样的信息矩阵条件数。较小的条件数意味着在相同参数尺度下，反演对扰动通常更稳定。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ### 数值练习 · MT2.0 与单轴板的 Fisher 信息
;;
;; 对相同的 SS304 参数集，令 $J=\partial y/\partial\vartheta$，其中 $\vartheta$
;; 是相对名义值的参数变化，$\Sigma$ 是观测噪声协方差。局部高斯近似下，较大的信息特征值
;; 表示该参数方向约束较强。
;;
;; $$
;; \begin{aligned}
;; \mathcal{I} &= J^{\mathsf{T}}\Sigma^{-1}J,\qquad
;; \tilde{\lambda}_i=\max(\lambda_i,10^{-12}), \\
;; D &= \sum_i\log_{10}\tilde{\lambda}_i,\qquad
;; \kappa_{\mathrm{MCP}}=\frac{\lambda_{\max}}{\max(\lambda_{\min},10^{-12})}.
;; \end{aligned}
;; $$
;;
;; 缓存给出了信息矩阵的特征谱，未提供原始灵敏度矩阵。在特征向量基底下，取等效灵敏度矩阵
;; $B=\operatorname{diag}(\sqrt{\tilde{\lambda}_i})$，则 $B^{\mathsf{T}}B$ 的特征值就是加下限后的谱。
;; 求解器返回行列式的自然对数，除以 $\ln 10$ 即可与 GMP-ISE 的 D-opt 分数比较。
;; 下限便于显示，不能恢复弱方向的可辨识性，因此同时报告最小原始特征值。
;; 两个试样应使用相同的参数尺度与观测噪声模型。单轴板的弱方向提示可补充多轴应变及剪切观测。

^{::clerk/visibility {:code :show :result :show}}
(def
  fisher-comparison
  (let [bundle (gmp/load-bundle)
        cases [[:identifiability_mt20 "MT2.0 缺口板"]
               [:identifiability_dogbone "常规单轴板"]]
        floor 1e-12]
    (mapv (fn [[case-key label]]
            (let [{:keys [eigenvalues d_optimality_score condition_number]} (get bundle case-key)
                  smallest (apply min eigenvalues)
                  largest (apply max eigenvalues)
                  zeros (vec (repeat (count eigenvalues) 0.0))
                  rows (mapv (fn [i eigenvalue]
                               (assoc zeros i (Math/sqrt (max floor eigenvalue))))
                             (range) eigenvalues)
                  {:keys [log-determinant]} (algo1/fisher-d-optimality rows)
                  score (/ log-determinant (Math/log 10.0))]
              {:specimen label
               :d_opt score
               :mcp_d_opt d_optimality_score
               :score_difference (- score d_optimality_score)
               :condition (/ largest (max floor smallest))
               :mcp_condition condition_number
               :min_eigenvalue smallest
               :floor_active (< smallest floor)}))
          cases)))

^{::clerk/visibility {:code :hide}}
(v/vl-chart
 {:title "同一参数尺度下的 Fisher 信息 · D-opt 分数"
  :height 125
  :data {:values fisher-comparison}
  :mark {:type "bar" :color "#126964"}
  :encoding {:y {:field "specimen" :type "nominal" :title nil :sort "-x"}
             :x {:field "d_opt" :type "quantitative" :title "带下限的 log₁₀ det"}
             :tooltip [{:field "specimen" :title "试样"}
                       {:field "d_opt" :title "重算 D-opt" :format ".4f"}
                       {:field "mcp_d_opt" :title "MCP D-opt" :format ".4f"}
                       {:field "min_eigenvalue" :title "最小原始特征值" :format ".2e"}
                       {:field "condition" :title "条件数" :format ".2e"}
                       {:field "floor_active" :title "触发下限"}]}})

;; ## 1.8 多智能体如何交接求解、布点与可靠度
;;
;; 规划角色写清载荷组合和失效判据，求解角色留下算例及收敛记录，反演角色交回参数与不确定性，
;; 布点角色给出测点与目标模态，可靠度角色计算风险，复核角色将结论回溯到假设和工具响应。
;; MCP 工具响应中的工况名、单位、状态和输出路径都应随结果记录。
;;
;; 设 $\boldsymbol{\Phi}_s$ 为候选测点上的目标模态矩阵。在同方差独立噪声和列满秩时，
;; 有效独立法 (EFI) 用投影矩阵对角线评估各测点对目标模态独立性的贡献。
;;
;; $$
;; \begin{aligned}
;; \mathbf{P}_{\mathrm{EFI}} &= \boldsymbol{\Phi}_s(\boldsymbol{\Phi}_s^{\mathsf{T}}\boldsymbol{\Phi}_s)^{-1}\boldsymbol{\Phi}_s^{\mathsf{T}}, \\
;; P_f &= \Pr\!\left(g(R,S)\leq 0\right)\approx\Phi_{\mathcal{N}}(-\beta),\qquad g(R,S)=R-S.
;; \end{aligned}
;; $$
;;
;; 每删除一个低贡献测点，都需重新计算贡献并检查剩余测点的秩。
;; $\Phi_{\mathcal{N}}$ 是标准正态分布的累积分布函数。一般 FORM 在变换后的标准正态空间上
;; 寻找离原点最近的极限状态点。用蒙特卡洛复核小失效概率时，应报告置信区间，并检查抽样预算。

^{::clerk/visibility {:code :hide}}
(v/interactive-lab
 {:id "1.8"
  :day "专题一 · Day 4 下午"
  :title "LLM 多智能体有限元系统（MCP + EFI 布点 + 可靠度）"
  :kernel "llm_multi_agent"
  :topic 1
  :animated? true
  :lead "将规划、有限元求解、参数反演、传感器布置、可靠度评估和复核分给六个角色。用 MCP 工具清单核对可执行步骤，再把模型假设和失效概率交给复核者。"
  :formula "\\begin{aligned} \\mathbf{P}_{\\mathrm{EFI}} &= \\boldsymbol{\\Phi}_s\\!\\left(\\boldsymbol{\\Phi}_s^{\\mathsf{T}}\\boldsymbol{\\Phi}_s\\right)^{-1}\\boldsymbol{\\Phi}_s^{\\mathsf{T}} \\\\ P_f &= \\Pr(R-S\\leq 0)\\approx\\Phi_{\\mathcal{N}}(-\\beta) \\end{aligned}"
  :guide "提高荷载后，极限状态分布怎样移动？增加 EFI 测点改善了哪些模态的信息量，又有哪些材料不确定性仍然存在？"
  :syllabus ["LLM Engineering Agent 核心循环：Goal → Planning → Tool Calling → Observation → Memory"
             "Structural Design / Parameter Inversion / Structural Damage 三大专职智能体"
             "Sensor Placement Agent：基于 FEM 模态振型与 Fisher 信息矩阵（EFI）优化传感器布局"
             "Reliability Analysis Agent（FORM + Monte Carlo）与 Multi-Agent Reviewer 闭环协同"]
  :sliders [["EFI 最优传感器数量" 2 6 1 4 2]
            ["材料承载力离散度 CV (%)" 3 18 0.5 8.0 15.0]
            ["服役设计荷载 S (kN)" 16 32 0.5 22.0 27.5]]
  :code ";; Clojure · 1.8 Fisher D-opt、EFI 布点与 FORM 可靠指标
;; 对照 fem-ai.algo.topic1 · llm_multi_agent
(let [mode-shapes [[0.25 0.70] [0.55 1.00] [0.85 0.55]
                   [1.00 -0.25] [0.80 -0.85] [0.45 -1.00]]
      sensor-count 4
      noise-sd 0.05
      resistance-mean-kn 30.0
      resistance-cv 0.08
      load-mean-kn 22.0
      load-sd-kn 2.0
      ;; 同方差独立噪声下，先按噪声标准差白化各测点的振型。
      rows (mapv (fn [row] (mapv #(/ % noise-sd) row)) mode-shapes)]
  (letfn [(information [sites]
            (reduce (fn [[a b d] [p q]] [(+ a (* p p)) (+ b (* p q)) (+ d (* q q))])
                    [0.0 0.0 0.0] (map rows sites)))
          (determinant [[a b d]] (- (* a d) (* b b)))
          (efi-scores [sites [a b d :as fim]]
            (let [det (determinant fim)]
              (assert (pos? det) \"目标模态矩阵必须列满秩\")
              (mapv (fn [site]
                      (let [[p q] (rows site)]
                        [site (/ (+ (* d p p) (* -2.0 b p q) (* a q q)) det)]))
                    sites)))
          (select-sites [sites]
            (if (= sensor-count (count sites))
              sites
              (let [[least-informative] (apply min-key second (efi-scores sites (information sites)))]
                (recur (filterv #(not= least-informative %) sites)))))
          (normal-density [z]
            (/ (Math/exp (* -0.5 z z)) (Math/sqrt (* 2.0 Math/PI))))
          (failure-probability [beta]
            ;; 对标准正态尾部用复合 Simpson 积分，再按 β 符号还原。
            (let [lower (min 12.0 (Math/abs (double beta)))
                  n 240
                  h (/ (- 12.0 lower) n)
                  weighted (for [i (range 1 n)]
                             (* (if (odd? i) 4.0 2.0)
                                (normal-density (+ lower (* i h)))))
                  tail (* (/ h 3.0) (+ (normal-density lower)
                                       (reduce + weighted)
                                       (normal-density 12.0)))]
              (if (neg? beta) (- 1.0 tail) tail)))]
    (let [sites (select-sites (vec (range (count rows))))
          [a b d :as fim] (information sites)
          scores (efi-scores sites fim)
          resistance-sd (* resistance-mean-kn resistance-cv)
          ;; 对独立正态 R、S 和线性极限状态 g=R−S，FORM 给出精确 β。
          beta (/ (- resistance-mean-kn load-mean-kn) (Math/hypot resistance-sd load-sd-kn))]
      {:sensors (mapv inc sites)
       :efi (mapv (fn [[site score]] {:sensor (inc site) :contribution score}) scores)
       :fisher [[a b] [b d]]
       :d-opt-log10 (Math/log10 (determinant fim))
       :beta beta
       :failure-probability (failure-probability beta)})))"})

^{::clerk/visibility {:code :hide}}
(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :biaxial_3d)]
  (v/fea-verification-card
   {:fea-key :biaxial_3d ; 视觉读本 fea_key: bayesian_al
    :title "ISO 16842 3D 十字双轴等双轴拉伸（SS304, β=1.0）"
    :note "贝叶斯更新用于选择下一次补测，HSRC 残差用于判断界面迭代是否收敛。两者的停止条件不同。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ### 数值练习 · 从可靠指标到失效概率
;;
;; 取 6 mm 厚度 DOE 的峰值力作为教学承载力均值 $\mu_R$。假设 $R$、$S$ 为独立正态变量，
;; 荷载标准差取 2 kN，分别比较 8% 和 15% 的承载力变异系数。对于这个线性极限状态，FORM
;; 给出的概率与正态差值的直接计算一致。
;;
;; $$
;; \sigma_R=\mu_R\,\mathrm{CV}_R,\qquad
;; \beta=\frac{\mu_R-\mu_S}{\sqrt{\sigma_R^2+\sigma_S^2}},\qquad
;; P_f=\Phi_{\mathcal{N}}(-\beta).
;; $$
;;
;; 下表用 FORM 迭代寻找设计点，保留可靠指标 $\beta$ 的符号。若平均荷载超过平均承载力，
;; 则 $\beta<0$，$P_f>0.5$。这些概率随假定分布而变，DOE 数据在此只提供承载力尺度。

^{::clerk/visibility {:code :show :result :show}}
(def
  form-reliability
  (let [points (:points (:doe_thickness (gmp/load-bundle)))
        resistance-mean (:estimated_peak_load_kn
                         (first (filter #(< (Math/abs (- (:param_value %) 0.006)) 1e-9)
                                        points)))
        load-sd 2.0
        limit-state (fn [[r s]] (- r s))]
    (vec (for [load-mean [16 18 22 26 30 32]
               cv [0.08 0.15]]
           (let [resistance-sd (* resistance-mean cv)
                 {:keys [beta pf converged?]}
                 (algo1/form-reliability limit-state
                                         [resistance-mean load-mean]
                                         [resistance-sd load-sd])]
             (assert converged? "FORM 未收敛，请检查极限状态与输入参数。")
             {:mean_r_kn resistance-mean
              :mean_s_kn load-mean
              :cv_pct (int (* 100.0 cv))
              :beta beta
              :pf pf})))))

^{::clerk/visibility {:code :hide}}
(clerk/table
 {:head ["承载力均值 (kN)" "荷载均值 (kN)" "承载力 CV (%)" "β" "P_f"]
  :rows (mapv (fn [{:keys [mean_r_kn mean_s_kn cv_pct beta pf]}]
                [(format "%.2f" mean_r_kn) mean_s_kn cv_pct (format "%.3f" beta) (format "%.4e" pf)])
              form-reliability)})

^{::clerk/visibility {:code :hide}}
(v/vl-chart
 {:title "FORM · 荷载均值与失效概率"
  :height 225
  :data {:values form-reliability}
  :mark {:type "line" :point true}
  :encoding {:x {:field "mean_s_kn" :type "quantitative" :title "荷载均值 (kN)"
                 :scale {:zero false}}
             :y {:field "pf" :type "quantitative" :title "失效概率（对数轴）" :scale {:type "log"}}
             :color {:field "cv_pct" :type "nominal" :title "承载力 CV (%)"}
             :tooltip [{:field "mean_s_kn" :title "荷载均值 (kN)"}
                       {:field "cv_pct" :title "承载力 CV (%)"}
                       {:field "beta" :title "可靠指标 β" :format ".3f"}
                       {:field "pf" :title "失效概率" :format ".4e"}]}})

^{::clerk/visibility {:code :hide}}
(v/quiz-card
 {:id "t1-d4"
  :title "Day 4 随堂自测"
  :question "增加 EFI 测点后，目标模态矩阵的最小奇异值增大。能据此直接降低可靠度分析中的承载力变异系数吗？"
  :options ["能，最小奇异值越大，材料批次越一致"
            "不能，先确认新观测约束了哪些参数，再用试验数据估计材料离散度"
            "能，只需保持荷载均值固定"
            "能，可以把材料变异系数除以测点数"]
  :answer-idx 1
  :explanation "EFI 改变模态的观测几何，可减轻部分反演方向的不确定性。材料批次的固有离散度需要来自具有代表性的材料观测。可靠度复核应追溯每个随机变量的估计依据，再检查失效概率对它的敏感性。"})
