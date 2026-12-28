#!/usr/bin/env python3
"""
Builds the single-file FEM-AI Interactive Visual Book
modeled directly on https://github.com/zhaoyul/sicm-emmy/tree/main/visual-book
covering the three course outlines (13 training days -> 20 interactive labs)
and embedding REAL finite-element simulations from hcGmsh / GMP-ISE.
"""
import base64
import re
import shutil
import subprocess
import json
import os
from pathlib import Path

ROOT = os.path.dirname(os.path.abspath(__file__))
SIM_JSON = os.path.join(ROOT, "sim_data", "project_real_fea_bundle.json")
OUT_HTML = os.path.join(ROOT, "index.html")
KATEX_DIST = Path(os.environ.get("KATEX_DIST", "./node_modules/katex/dist"))

with open(SIM_JSON, "r", encoding="utf-8") as f:
    REAL_FEA = json.load(f)

with open(os.path.join(ROOT, "kernels_topic1.js"), "r", encoding="utf-8") as f:
    K1 = f.read()
with open(os.path.join(ROOT, "kernels_topic2.js"), "r", encoding="utf-8") as f:
    K2 = f.read()
with open(os.path.join(ROOT, "kernels_topic3.js"), "r", encoding="utf-8") as f:
    K3 = f.read()

# The formula and code literals mirror the Clerk notebooks by chapter ID.
CHAPTERS = [
    # ===================== TOPIC 1 (Days 1-4 -> 8 Chapters) =====================
    {
        "id": "1.1", "topic": 1, "day": "专题一 · Day 1 上午",
        "title": "柔性起重机 FEM–MBD 动力学与参数化数据库",
        "lead": "小车制动会同时激发主梁弯曲和吊载摆动。用拉丁超立方抽取质量、速度、刚度和索长组合，记录峰值与发生时刻，才能区分静载挠度与瞬态放大。",
        "kernel": "crane_fem_mbd", "animated": True,
        "formula": r"\begin{aligned} \mathbf{M}\ddot{\mathbf{q}}+\mathbf{C}\dot{\mathbf{q}}+\mathbf{K}\mathbf{q} &= \boldsymbol{\phi}(x_t)P(t) \\ \ddot{\theta}+\frac{g}{L_c}\sin\theta &= -\frac{a_t}{L_c}\cos\theta \end{aligned}",
        "sliders": [
            ["吊重质量 m (t)", 5, 45, 1, 20, 40],
            ["小车运行速度 v (m/s)", 0.5, 4.0, 0.1, 2.0, 3.6],
            ["主梁弯曲刚度系数 EI", 0.4, 2.2, 0.05, 1.0, 0.55],
            ["吊索长度 L_c (m)", 2.0, 10.0, 0.1, 5.0, 8.5]
        ],
        "guide": "切到重载组，再只改变索长。摆角峰值与挠度峰值是否同步？用周期 2π√(L_c/g) 解释相位差。",
        "syllabus": [
            "FEM-AI 与机械系统动力学导论：刚体/柔性体/FEM–MBD 单双向耦合区别",
            "Clojure 数值计算、参数数据整理、Vega-Lite 可视化与自动化接口",
            "Euler–Bernoulli / Timoshenko 梁单元、质量/阻尼/刚度矩阵与瞬态时间积分",
            "参数化采样（Random Sampling / Latin Hypercube Sampling）与 CSV 数据库标准化"
        ],
        "code": """;; Clojure · 1.1 柔性起重机 RK4 刚柔耦合求解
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
       :small-angle-period-s (* 2.0 Math/PI (Math/sqrt (/ rope-m gravity)))})))""",
        "fea_key": "tensile_q235_3d",
        "fea_note": "Q235 拉伸给出材料刚度与屈服尺度。代入梁模型前，还需要截面惯性矩和支承条件。"
    },
    {
        "id": "1.2", "topic": 1, "day": "专题一 · Day 1 下午",
        "title": "经典机器学习代理模型：Linear / SVR / GPR / 决策树",
        "lead": "同一批有限元样本可以训练多种代理。线性模型给出趋势，回归树按区间划分，SVR 与高斯过程借助核函数描述曲率。高斯过程还给出依赖核假设的预测不确定度。",
        "kernel": "ml_surrogates", "animated": False,
        "formula": r"\begin{aligned} \mu_* &= \mathbf{k}_*^{\mathsf{T}}(\mathbf{K}+\sigma_n^2\mathbf{I})^{-1}\mathbf{y} \\ \sigma_*^2 &= k(x_*,x_*)-\mathbf{k}_*^{\mathsf{T}}(\mathbf{K}+\sigma_n^2\mathbf{I})^{-1}\mathbf{k}_* \end{aligned}",
        "sliders": [
            ["FEM 训练样本数 N", 6, 30, 1, 12, 24],
            ["观测/离散噪声幅值", 0.0, 3.0, 0.1, 0.8, 2.2],
            ["RBF 核特征长度 ℓ", 0.08, 0.55, 0.01, 0.22, 0.10],
            ["代理模型 (0=GPR 1=SVR 2=Lin 3=Tree)", 0, 3, 1, 0, 2]
        ],
        "guide": "在 GPR 与线性回归间切换。哪里偏差最大？若只能补算一个点，选置信带最宽处还是曲率最大处？",
        "syllabus": [
            "多元线性回归（Linear Regression）参数相关性与非线性局限",
            "支持向量回归（SVR）：ε-不敏感间隔、支持向量、Linear/RBF 核与 C/ε/γ 调参",
            "高斯过程回归（GPR）：核矩阵求逆、预测均值与方差置信区间可视化",
            "决策树回归（Decision Tree）、Parity Plot、K-Fold 交叉验证、网格搜索与计算加速比"
        ],
        "code": """;; Clojure · 1.2 OLS、岭回归与 RBF 高斯过程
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
            x-test))))""",
        "fea_key": "doe_thickness",
        "fea_note": "厚度扫描来自 MCP 解析估算。将八个估算工况与下方独立拉伸算例区分开，验证时按厚度留出整组样本。"
    },
    {
        "id": "1.3", "topic": 1, "day": "专题一 · Day 2 上午",
        "title": "框架结构集成学习与物理引导特征工程（PG-FE）",
        "lead": "侧移尺度 FH³/(EI) 具有长度量纲。把它加入几何特征，可让树模型直接利用弯曲规律。Stacking 的第二层只用折外预测训练，避免把训练误差当作泛化能力。",
        "kernel": "ensemble_pgfe", "animated": False,
        "formula": r"\begin{aligned} \phi_{\mathrm{phys}} &= \frac{F_h H^3}{E I_{\mathrm{col}}} \\ \widehat{\delta}_{\mathrm{stack}} &= g_{\mathrm{meta}}\!\left(\widehat{\delta}_{\mathrm{RF}}(\mathbf{x},\phi_{\mathrm{phys}}),\,\widehat{\delta}_{\mathrm{XGB}}(\mathbf{x},\phi_{\mathrm{phys}})\right) \end{aligned}",
        "sliders": [
            ["框架跨度 L (m)", 3.0, 9.0, 0.2, 6.0, 8.0],
            ["框架层高 H (m)", 2.5, 6.0, 0.1, 4.0, 5.4],
            ["顶部水平推力 Fh (kN)", 20, 220, 5, 100, 180],
            ["启用物理引导特征 PG-FE (0=否 1=是)", 0, 1, 1, 1, 0]
        ],
        "guide": "固定样本量，开关物理特征。哪种模型的 RMSE 变化最大？将高度范围移到训练区间之外，结论会保持吗？",
        "syllabus": [
            "二维门式框架有限元建模（梁柱单元、边界约束、静力推覆分析与 2000 组批量库）",
            "Bagging 与 Bootstrap 采样：Random Forest 回归原理、树深度与特征重要性",
            "Boosting 梯度提升：XGBoost 二阶泰勒展开、正则化与学习率控制",
            "Stacking（Base Learner + Meta Learner）与 Original / +Physics / Physics Only 特征消融"
        ],
        "code": """;; Clojure · 1.3 门式框架残差提升与平衡惩罚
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
       :physics-features-and-penalty (train-and-test training holdout guided penalty)})))""",
        "fea_key": "biaxial_3d",
        "fea_note": "双轴加载需要同时记录两个方向的响应。单一载荷标量不足以描述应力路径。"
    },
    {
        "id": "1.4", "topic": 1, "day": "专题一 · Day 2 下午",
        "title": "热传导-对流多场代理（MLP）与物理引导主动学习（PGAL）",
        "lead": "主动学习把下一次求解留给最有信息的工况。集成预测的分歧提示模型欠缺样本，温度梯度则标记边界层。两项归一化后，权重才有稳定含义。",
        "kernel": "thermal_pgal", "animated": False,
        "formula": r"\begin{aligned} \mathrm{Pe} &= \frac{\lVert\mathbf{v}\rVert L}{\kappa} \\ a_{\mathrm{PGAL}}(x) &= \frac{\sigma_{\mathrm{ens}}(x)}{\max \sigma_{\mathrm{ens}}} + \alpha\,\frac{\lVert\nabla T(x)\rVert}{\max\lVert\nabla T\rVert} \end{aligned}",
        "sliders": [
            ["对流佩克莱数 Pe", 0.2, 8.0, 0.1, 2.8, 6.5],
            ["有限元计算预算 N", 10, 60, 2, 28, 50],
            ["物理梯度引导权重 α", 0.0, 1.0, 0.05, 0.75, 0.0]
        ],
        "guide": "固定预算，逐渐增大梯度权重。新增点集中在哪里？如果高梯度区已经采得很密，会漏掉哪些区域？",
        "syllabus": [
            "用 Clojure 自动化驱动热传导-对流多场求解器并整理批量温度场",
            "MLP 多层感知机温度场代理模型与 FEM 速度对比",
            "Active Learning（基于集成方差不确定性的在线闭环采样与重训）",
            "Physics-Guided Active Learning（PGAL）融合温度梯度/对流物理指标与 Codex 实验自动化"
        ],
        "code": """;; Clojure · 1.4 二维热场松弛与物理引导采样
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
      {:pe pe :gradient-weight alpha :next-samples (vec (take 3 ranked))})))""",
        "fea_key": "thermal_3d",
        "fea_note": "从热场中找出梯度较大的区域，思考如何布置新增采样点。载荷曲线反映热力耦合响应。"
    },
    {
        "id": "1.5", "topic": 1, "day": "专题一 · Day 3 上午",
        "title": "结构健康监测（SHM）与深度学习振动损伤识别",
        "lead": "刚度降低会改变模态频率。FFT 能定位主峰，时序网络则从多通道记录中识别损伤。扩张因果卷积用间隔采样扩大感受野，同时避免读入未来信号。",
        "kernel": "shm_deep_learning", "animated": True,
        "formula": r"\begin{aligned} f_1(d) &= f_{1,0}\sqrt{1-0.72\,d} \\ y[t] &= \sum_{k=0}^{K-1} w_k\,x[t-sk] \end{aligned}",
        "sliders": [
            ["局部刚度损伤 100d (%)", 0, 55, 1, 24, 45],
            ["加速度传感器噪声幅值", 0.0, 0.30, 0.01, 0.06, 0.22],
            ["分类模型 (0=1D-CNN 1=RNN 2=LSTM 3=GRU 4=TCN)", 0, 4, 1, 4, 1]
        ],
        "guide": "增加损伤比并观察频谱主峰。再提高噪声，对比 RNN 和 TCN 的混淆矩阵，哪两类最容易混淆？",
        "syllabus": [
            "结构动力学方程、Rayleigh 阻尼、Newmark 瞬态积分与 4 测点加速度时间序列生成",
            "FFT 频谱特征提取、滑动窗口分割（Window Size / Stride）与工况级数据划分",
            "1D-CNN、RNN、LSTM（三门控）、GRU（二门控）与 TCN（因果/扩张卷积+残差块）",
            "Accuracy、Precision、Recall、F1-Score 与 4×4 Confusion Matrix 多工况抗噪评测"
        ],
        "code": """;; Clojure · 1.5 振动 DFT 频谱、因果 1D-CNN 与 LSTM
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
       :lstm-final {:hidden h :cell c}})))""",
        "fea_key": "chaboche",
        "fea_note": "对比循环应变漂移与滞回耗能。将循环数据用于损伤识别时，训练集和测试集应按试件划分。"
    },
    {
        "id": "1.6", "topic": 1, "day": "专题一 · Day 3 下午",
        "title": "有限元网格图表示与消息传递图神经网络（MPNN / GNN）",
        "lead": "把杆件看成边，把位移、荷载和约束看成节点特征。每层消息传递扩大一跳感受野，但局部聚合本身并不保证全局力平衡。",
        "kernel": "gnn_truss", "animated": True,
        "formula": r"\begin{aligned} \mathbf{m}_{j\to i} &= \phi_e\!\left(\mathbf{h}_j,\mathbf{h}_i,\mathbf{e}_{ji}\right) \\ \mathbf{h}_i' &= \phi_v\!\left(\mathbf{h}_i,\sum_{j\in\mathcal{N}(i)}\mathbf{m}_{j\to i}\right) \end{aligned}",
        "sliders": [
            ["跨中节点荷载 F (kN)", 20, 260, 5, 120, 220],
            ["杆件弹性模量 E (GPa)", 70, 260, 1, 206, 72],
            ["GNN 消息传递层数 (Hops)", 1, 4, 1, 3, 1]
        ],
        "guide": "从一跳增至四跳，跨中预测何时接近有限元解？改变桁架跨度后，应怎样检查支座信息能否传到跨中？",
        "syllabus": [
            "有限元网格（Nodes/Elements/BCs/Loads）向图结构（Node Features & Edge Features）的无损映射",
            "Message Passing 三步机制：Message Function → Aggregation → Node Update",
            "GCN 与 MPNN 架构差异、多层感受野与物理平衡约束损失",
            "新材料参数 E、新截面积 A 及跨拓扑工况下的插值与外推泛化能力评估"
        ],
        "code": """;; Clojure · 1.6 二维桁架刚度组装与 MPNN 消息传递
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
       :max-free-residual-n (apply max (map #(Math/abs (- (edge-forces %) (load %))) free))})))""",
        "fea_key": "senb_fracture",
        "fea_note": "观察裂尖附近网格与远场的尺度差异。图网络应同时编码边长和单元连接关系。"
    },
    {
        "id": "1.7", "topic": 1, "day": "专题一 · Day 4 上午",
        "title": "物理信息神经网络（FEM-PINN）与反问题刚度反演",
        "lead": "损伤反演同时估计位移函数和刚度退化比。自动微分给出速度与加速度，动力平衡残差把未知参数与测量数据联系起来。只有位移拟合良好仍可能无法识别刚度。",
        "kernel": "fem_pinn_inverse", "animated": True,
        "formula": r"\begin{aligned} r_{\theta,d}(t) &= m\ddot{u}_{\theta}+c\dot{u}_{\theta}+k(1-d)u_{\theta} \\ \mathcal{L} &= \mathcal{L}_{\mathrm{data}}+\lambda_{\mathrm{phys}}\left\langle r_{\theta,d}^2\right\rangle+\mathcal{L}_{\mathrm{IC}} \end{aligned}",
        "sliders": [
            ["结构真实损伤比 d", 0.05, 0.55, 0.01, 0.30, 0.48],
            ["物理方程损失权重 λ_phys", 0.0, 2.0, 0.05, 1.0, 0.0],
            ["传感器观测噪声 σ", 0.0, 0.25, 0.01, 0.08, 0.20]
        ],
        "guide": "将物理权重调到零，损伤参数还有梯度吗？恢复权重后分别比较观测区与外推区的误差。",
        "syllabus": [
            "数据驱动神经网络与 PINNs 的本质差异：自动微分构建高阶导数物理残差",
            "FEM 与 PINN 的三种结合模式：数据融合、离散物理约束、可训练参数反演",
            "Forward FEM-PINN 结构动力位移/速度/加速度同步预测与外推验证",
            "Inverse PINN：将局部刚度退化比设为可训练参数并用梯度联合反演"
        ],
        "code": """;; Clojure · 1.7 配点 PDE 残差与弹性模量反演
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
       :physics-loss-after (loss next-e)})))""",
        "fea_key": "identifiability",
        "fea_note": "比较两种试样的信息矩阵条件数。较小的条件数意味着在相同参数尺度下，反演对扰动通常更稳定。"
    },
    {
        "id": "1.8", "topic": 1, "day": "专题一 · Day 4 下午",
        "title": "LLM 多智能体有限元系统（MCP + EFI 布点 + 可靠度）",
        "lead": "将规划、有限元求解、参数反演、传感器布置、可靠度评估和复核分给六个角色。用 MCP 工具清单核对可执行步骤，再把模型假设和失效概率交给复核者。",
        "kernel": "llm_multi_agent", "animated": True,
        "formula": r"\begin{aligned} \mathbf{P}_{\mathrm{EFI}} &= \boldsymbol{\Phi}_s\!\left(\boldsymbol{\Phi}_s^{\mathsf{T}}\boldsymbol{\Phi}_s\right)^{-1}\boldsymbol{\Phi}_s^{\mathsf{T}} \\ P_f &= \Pr(R-S\leq 0)\approx\Phi_{\mathcal{N}}(-\beta) \end{aligned}",
        "sliders": [
            ["EFI 最优传感器数量", 2, 6, 1, 4, 2],
            ["材料承载力离散度 CV (%)", 3, 18, 0.5, 8.0, 15.0],
            ["服役设计荷载 S (kN)", 16, 32, 0.5, 22.0, 27.5]
        ],
        "guide": "提高荷载后，极限状态分布怎样移动？增加 EFI 测点改善了哪些模态的信息量，又有哪些材料不确定性仍然存在？",
        "syllabus": [
            "LLM Engineering Agent 核心循环：Goal → Planning → Tool Calling → Observation → Memory",
            "Structural Design / Parameter Inversion / Structural Damage 三大专职智能体",
            "Sensor Placement Agent：基于 FEM 模态振型与 Fisher 信息矩阵（EFI）优化传感器布局",
            "Reliability Analysis Agent（FORM + Monte Carlo）与 Multi-Agent Reviewer 闭环协同"
        ],
        "code": """;; Clojure · 1.8 Fisher D-opt、EFI 布点与 FORM 可靠指标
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
              (assert (pos? det) "目标模态矩阵必须列满秩")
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
       :failure-probability (failure-probability beta)})))""",
        "fea_key": "bayesian_al",
        "fea_note": "贝叶斯更新用于选择下一次补测，HSRC 残差用于判断界面迭代是否收敛。两者的停止条件不同。"
    },

    # ===================== TOPIC 2 (Days 1-5 -> 7 Chapters) =====================
    {
        "id": "2.1", "topic": 2, "day": "专题二 · Day 1–2",
        "title": "PDE 数学结构与 FDM / FEM 弱形式 / PINN 统一对照",
        "lead": "稳态平衡、扩散和波传播分别体现椭圆、抛物和双曲方程的特征。对泊松方程分部积分，把一个导数转移给检验函数，就能使用分段线性的有限元基函数。",
        "kernel": "pde_fdm_fem_pinn", "animated": True,
        "formula": r"\begin{aligned}-\nabla\cdot(k\nabla u)&=f,\quad x\in\Omega,\\[3pt] u|_{\Gamma_D}&=\bar u,\quad (k\nabla u\cdot n)|_{\Gamma_N}=\bar t,\\[3pt] \int_\Omega k\nabla u\cdot\nabla v\,d\Omega&=\int_\Omega fv\,d\Omega+\int_{\Gamma_N}\bar t\,v\,d\Gamma,\quad v|_{\Gamma_D}=0.\end{aligned}",
        "sliders": [
            ["FEM 单元剖分数 N_e", 3, 16, 1, 6, 14],
            ["PDE 类型 (0=椭圆 1=抛物 2=双曲)", 0, 2, 1, 0, 2],
            ["PINN 隐藏层深度", 1, 6, 1, 4, 2]
        ],
        "guide": "切换三类方程，比较幅值随时间的变化。对光滑的泊松解，网格步长减半后，线性插值的 L² 误差约缩小几倍？",
        "syllabus": [
            "固体平衡/线弹性/超弹性/塑性、不可压缩 Navier-Stokes 与稳瞬态热传导 PDE 推导",
            "偏微分方程三大分类（椭圆/抛物/双曲）与强形式、弱形式、变分形式等价转换",
            "FDM、FEM 与 PINN 在离散机制、物理约束、数据需求与求解目标四维对比",
            "深度网络、激活函数（tanh/sin）、自动微分、正则化与优化器（Adam+L-BFGS）"
        ],
        "code": """;; Clojure · 2.1 一维泊松方程的 P1 FEM 与配置点残差 · fem-ai.algo.topic2
(letfn [(exact [x] (Math/sin (* Math/PI x)))
        (load-at [x] (* Math/PI Math/PI (exact x)))
        (thomas [diagonal off-diagonal rhs]
          ;; 前向消元保存修正后的上对角和右端，再逆序回代。
          (let [rows (reduce (fn [rows load]
                               (let [[upper load-prev] (peek rows)
                                     pivot (- diagonal (* off-diagonal upper))]
                                 (conj rows [(/ off-diagonal pivot)
                                             (/ (- load (* off-diagonal load-prev)) pivot)])))
                             [[0.0 0.0]]
                             rhs)]
            (vec (reduce (fn [solution [upper load]]
                           (conj solution (- load (* upper (first solution)))))
                         '(0.0)
                         (rseq (subvec rows 1))))))
        (p1-fem [elements]
          (let [h (/ 1.0 elements)
                offset (/ 0.5 (Math/sqrt 3.0))
                gauss-points [(- 0.5 offset) (+ 0.5 offset)]
                loads (reduce (fn [loads [element s]]
                                (let [weighted-load (* 0.5 h (load-at (* h (+ element s))))]
                                  (-> loads
                                      (update element + (* weighted-load (- 1.0 s)))
                                      (update (inc element) + (* weighted-load s)))))
                              (vec (repeat (inc elements) 0.0))
                              (for [element (range elements), s gauss-points] [element s]))]
            ;; 消去左、右端的零 Dirichlet 自由度。
            (into [0.0] (thomas (/ 2.0 h) (/ -1.0 h) (subvec loads 1 elements)))))
        (collocation-residual [trial-xx x]
          (- (- (trial-xx x)) (load-at x)))]
  (let [meshes [8 16 32]
        points (mapv #(/ % 8.0) (range 1 8))
        ;; 试探场 0.9 sin(πx) 满足边界条件，这里直接给出解析二阶导数。
        trial-xx #(* -0.9 (load-at %))
        residuals (mapv #(collocation-residual trial-xx %) points)]
    {:fem (mapv (fn [elements]
                  (let [nodes (p1-fem elements)]
                    {:elements elements
                     :max-nodal-error
                     (apply max (map-indexed (fn [i u]
                                               (abs (- u (exact (/ (double i) elements)))))
                                             nodes))}))
                meshes)
     :collocation-mse (/ (reduce + (map #(* % %) residuals)) (count residuals))}))""",
        "fea_key": "tensile_q235_3d",
        "fea_note": "对照拉伸反力与位移。弱形式中的边界力对虚位移做功，反力也可用于检验整体平衡。"
    },
    {
        "id": "2.2", "topic": 2, "day": "专题二 · Day 3 上午",
        "title": "经典 PINN 奠基案例：Burgers 方程非线性激波与参数反演",
        "lead": "黏性 Burgers 方程中，对流使波前变陡，扩散抑制梯度增长。正问题给定黏度求速度，反问题则利用速度观测与方程残差共同估计黏度。",
        "kernel": "burgers_pinn", "animated": True,
        "formula": r"\begin{aligned}\partial_t u+u\,\partial_x u&=\nu\,\partial_{xx}u, && -1<x<1,\quad t>0,\\[3pt] u(x,0)&=-\sin(\pi x), && u(\pm 1,t)=0.\end{aligned}",
        "sliders": [
            ["运动粘性系数 ν", 0.005, 0.080, 0.001, 0.012, 0.005],
            ["PINN 配置点数 N_f", 20, 400, 5, 180, 35],
            ["观测数据噪声水平", 0.0, 0.12, 0.01, 0.02, 0.09]
        ],
        "guide": "降低 ν 后再减少配置点，中心陡层的斜率有何变化？正黏度下的光滑陡层和无黏极限的间断有何区别？",
        "syllabus": [
            "Raissi et al. (2019) PINN 开山论文精读：正问题、逆问题与连续/离散时间模型",
            "连续时间 PINN 的建模流程：时空域、Dirichlet 边界、初始条件与 PDE 残差",
            "Burgers 方程强非线性激波捕捉：网络架构（FNN/MFNN）、Glorot 初始化与损失配权",
            "反问题可微学习：从稀疏含噪观测联合辨识隐藏 PDE 粘性系数 ν"
        ],
        "code": """;; Clojure · 2.2 Burgers 强残差与黏度反演 · fem-ai.algo.topic2
(letfn [(residual [nu {:keys [u ut ux uxx]}]
          (- (+ ut (* u ux)) (* nu uxx)))
        (traveling-wave [nu speed amplitude x t]
          (let [scale (/ amplitude (* 2.0 nu))
                q (Math/tanh (* scale (- x (* speed t))))
                sech-squared (- 1.0 (* q q))
                ux (* (- amplitude) scale sech-squared)]
            {:u (- speed (* amplitude q))
             :ut (* (- speed) ux)
             :ux ux
             :uxx (* 2.0 amplitude scale scale q sech-squared)}))
        (mean [values] (/ (reduce + values) (count values)))
        (loss [nu samples]
          (mean (map (fn [sample]
                       (let [r (residual nu sample)]
                         (* r r)))
                     samples)))
        (viscosity-gradient [nu samples]
          ;; 固定试探场时，∂r/∂ν = -u_xx。
          (mean (map #(* -2.0 (:uxx %) (residual nu %)) samples)))]
  ;; 用黏性行波生成合成观测及其导数，固定场后演示单次黏度更新。
  (let [true-nu 0.05
        samples (vec (for [t [0.0 0.25 0.5], i (range -8 9)]
                       (traveling-wave true-nu 0.25 0.4 (/ i 10.0) t)))
        nu 0.02
        gradient (viscosity-gradient nu samples)
        curvature (* 2.0 (mean (map #(* (:uxx %) (:uxx %)) samples)))
        learning-rate (/ 0.5 curvature)
        updated-nu (max 1.0e-8 (- nu (* learning-rate gradient)))]
    {:true-nu true-nu
     :initial-nu nu
     :gradient gradient
     :updated-nu updated-nu
     :loss-before (loss nu samples)
     :loss-after (loss updated-nu samples)
     :forward-loss (loss true-nu samples)}))""",
        "fea_key": "hsrc",
        "fea_note": "HSRC 的界面误差历史展示了迭代收敛。它和 Burgers 方程的配置点残差定义不同，数值不能直接比较。"
    },
    {
        "id": "2.3", "topic": 2, "day": "专题二 · Day 3 & Day 5",
        "title": "深度能量法（DEM）与混合深能法（mDEM）应力集中突破",
        "lead": "深能量法用位移的一阶导数构造势能，混合方法另设应力输出并约束本构一致性。孔边的应力峰值对积分点分布很敏感，整体能量收敛未必意味着峰值准确。",
        "kernel": "dem_mdem_stress", "animated": False,
        "formula": r"\begin{aligned}\Pi[u_\theta]&=\int_\Omega\Psi\bigl(\varepsilon(u_\theta)\bigr)\,d\Omega-\ell(u_\theta),\\[3pt] \theta^\star_{\mathrm{DEM}}&\in\arg\min_\theta\Pi[u_\theta],\\[3pt] \mathcal L_{\mathrm{mDEM}}&=\Pi[u_\theta]+\lambda\int_\Omega\bigl\lVert\sigma_\theta-C:\varepsilon(u_\theta)\bigr\rVert^2\,d\Omega.\end{aligned}",
        "sliders": [
            ["圆孔半径比 a/W", 0.12, 0.38, 0.01, 0.22, 0.34],
            ["求解范式 (0=mDEM 1=DEM 2=经典PINN)", 0, 2, 1, 0, 2],
            ["Delaunay 局部加密倍率", 1.0, 4.0, 0.1, 2.5, 1.0]
        ],
        "guide": "切换三种方法比较孔边峰值。无限大板单轴拉伸圆孔的理论集中系数为 3，有限宽板和双缺口板还能直接套用吗？",
        "syllabus": [
            "深度能量法（DEM/DRM）：最小势能原理与深度学习损失函数的数学同构性",
            "线弹性势能的一阶导数与自然边界条件的弱施加",
            "Computers & Geotechnics 弹塑性地基 Footing 正/逆问题：自适应采样与指数加速",
            "JCP 混合深能法（mDEM）：增广应力网络输出 + Delaunay 积分估计孔口/缺口应力集中"
        ],
        "code": """;; Clojure · 2.3 Kirsch 圆孔应力与 DEM / mDEM 势能 · fem-ai.algo.topic2
(letfn [(kirsch-hoop-ratio [theta]
          ;; 无限板单轴拉伸，r = a，θ 从远场拉伸方向量起。
          (- 1.0 (* 2.0 (Math/cos (* 2.0 theta)))))
        (triangle-integral [f [[ax ay] [bx by] [cx cy]]]
          (let [abx (- bx ax), aby (- by ay)
                acx (- cx ax), acy (- cy ay)
                area (* 0.5 (abs (- (* abx acy) (* aby acx))))
                ;; 三点二阶规则，每点物理权重为单元面积的三分之一。
                points [[1/6 1/6] [2/3 1/6] [1/6 2/3]]]
            (* (/ area 3.0)
               (reduce + (for [[s t] points]
                           (f (+ ax (* s abx) (* t acx))
                              (+ ay (* s aby) (* t acy))))))))
        (potential-energy [triangles strain-energy-density body-work-density traction-work]
          (- (reduce + (map #(triangle-integral strain-energy-density %) triangles))
             (reduce + (map #(triangle-integral body-work-density %) triangles))
             traction-work))]
  (let [mesh [[[0 0] [1 0] [1 1]] [[0 0] [1 1] [0 1]]]
        ;; 单位方板平面应力，E = 1，零体力，右边施加单位拉力。
        ;; u = [a x, -ν a y] 给出 σ_xx = a，其余应力分量为零。
        potential (fn [a]
                    (let [strain-energy-density (* 0.5 a a)
                          traction-work (* 1.0 a)]
                      (potential-energy mesh (constantly strain-energy-density)
                                        (constantly 0.0) traction-work)))
        slope 1.0
        independent-stress 0.9
        constitutive-error (- independent-stress slope)
        traction-error (- independent-stress 1.0)]
    {:kirsch-stress-concentration (kirsch-hoop-ratio (/ Math/PI 2.0))
     :potential-by-slope (mapv (fn [a] [a (potential a)]) [0.5 1.0 1.5])
     ;; 均匀 σ_xx 的本构罚项和右边牵引罚项，面积与边长均为 1。
     :mixed-loss (+ (potential slope) (* 10.0 constitutive-error constitutive-error)
                    (* traction-error traction-error))}))""",
        "fea_key": "mt20_notch",
        "fea_note": "在缺口与孔边寻找应力集中区。核验应力网络时，应在相同几何、边界和载荷下逐点比较。"
    },
    {
        "id": "2.4", "topic": 2, "day": "专题二 · Day 4 上午",
        "title": "固结渗流弱形式发现、混合变量层流与因果权重 Causal PINN",
        "lead": "固结系数控制孔压消散速度。弱形式可减小直接对带噪数据求导的影响，因果加权则用早期残差调节后续时间片的训练权重。两种方法处理不同的误差来源。",
        "kernel": "consolidation_causal_pinn", "animated": True,
        "formula": r"\begin{aligned}\partial_t u&=c_v\,\partial_{zz}u,\qquad T_v=\frac{c_v t}{H_d^2},\\[3pt] w_i&=\exp\!\left(-\varepsilon\sum_{k=1}^{i-1}\mathcal L_r(t_k)\right),\qquad w_1=1.\end{aligned}",
        "sliders": [
            ["土体固结系数 c_v", 0.2, 2.5, 0.1, 1.0, 1.8],
            ["因果权重强度 ε", 0.0, 5.0, 0.2, 2.4, 0.0],
            ["孔压观测噪声 (%)", 0.0, 12.0, 0.5, 4.0, 10.0]
        ],
        "guide": "先固定噪声比较两种反演，再把 ε 从零调高。早期残差较大时，最后一个时间片还能获得多少梯度？",
        "syllabus": [
            "稀疏回归（L0/L1/L2）与弱形式科学发现：试探函数、相容性条件与强/弱形式抗噪对比",
            "Terzaghi 固结渗流正反问题建模与 Clojure 傅里叶级数核对",
            "不可压缩层流圆柱绕流：混合变量（速度-压力-应力）PINN 提升可训练性",
            "CMAME 因果关系 PINN（Respecting Causality）：指数权重与固定权重梯度"
        ],
        "code": """;; Clojure · 2.4 Terzaghi 傅里叶固结与 Causal PINN · fem-ai.algo.topic2
(letfn [(degree-of-consolidation [cv drainage-length t terms]
          (if (zero? t)
            0.0
            (let [tv (/ (* cv t) (* drainage-length drainage-length))
                  pi-squared (* Math/PI Math/PI)]
              (- 1.0
                 (* (/ 8.0 pi-squared)
                    (reduce + (for [m (range terms)
                                    :let [odd (inc (* 2 m))
                                          odd-squared (* odd odd)]]
                                (/ (Math/exp (* -0.25 odd-squared pi-squared tv))
                                   odd-squared))))))))
        (causal-weights [epsilon losses]
          ;; 排除当前时间片的损失，首片之前的累计损失为零。
          (mapv #(Math/exp (* (- epsilon) %))
                (butlast (reductions + 0.0 losses))))]
  (let [cv 1.0
        drainage-length 1.0
        losses [1.0 0.4 0.3 0.1]
        weights (causal-weights 2.4 losses)
        slices (count losses)]
    {:consolidation (mapv (fn [t] [t (degree-of-consolidation cv drainage-length t 96)])
                           [0.0 0.197 0.848])
     :weights weights
     :weighted-mean-loss (/ (reduce + (map * weights losses)) slices)
     ;; 对各片损失求偏导时固定权重。
     :loss-gradients (mapv #(/ % slices) weights)}))""",
        "fea_key": "creep",
        "fea_note": "蠕变寿命来自恒温恒应力分析。下方热力加载曲线用于对照，横坐标为位移，不能据此读取持久时间。"
    },
    {
        "id": "2.5", "topic": 2, "day": "专题二 · Day 4 下午",
        "title": "物理编码循环卷积网络（PeRCNN & Π-Block 反应-扩散）",
        "lead": "Gray–Scott 模型将扩散与局部反应分开。PeRCNN 用固定卷积近似拉普拉斯算子，用乘积块表示 uv² 等非线性项。时间步长仍须满足离散稳定性要求。",
        "kernel": "percnn_reaction_diffusion", "animated": True,
        "formula": r"\begin{aligned}\partial_t u&=D_u\Delta u-uv^2+F(1-u),\\[3pt] \partial_t v&=D_v\Delta v+uv^2-(F+k)v.\end{aligned}",
        "sliders": [
            ["进料速率 F", 0.015, 0.065, 0.001, 0.036, 0.054],
            ["反应衰减率 k", 0.045, 0.070, 0.001, 0.060, 0.062],
            ["扩散系数缩放 D", 0.6, 1.4, 0.05, 1.0, 1.2]
        ],
        "guide": "保持扩散系数不变，分别调整供给率和消耗率。斑点何时连成条纹？减半时间步长后图案是否保持？",
        "syllabus": [
            "反应-扩散（Reaction–Diffusion）时空动力学建模",
            "物理编码网络（PeRCNN）架构：固定有限差分卷积核硬编码空间微分算子",
            "Π-Block 普适多项式逼近：并行 1×1 卷积逐元素相乘精确表达 u·v² 等非线性项",
            "稀疏方程发现与物理归纳偏置对外推误差的影响"
        ],
        "code": """;; Clojure · 2.5 PeRCNN 周期卷积与 Gray–Scott Π-Block · fem-ai.algo.topic2
(letfn [(laplacian [grid channel row col h]
          (let [height (count grid)
                width (count (first grid))
                at (fn [r c] (get-in grid [(mod r height) (mod c width) channel]))]
            (/ (- (+ (at (dec row) col) (at (inc row) col)
                     (at row (dec col)) (at row (inc col)))
                  (* 4.0 (at row col)))
               (* h h))))
        (pi-block [u v]
          ;; 三个固定 1×1 卷积分别选出 u、v、v，逐点相乘。
          (* u v v))
        (gray-scott-step [grid {:keys [du dv feed kill h dt]}]
          (mapv (fn [row cells]
                  (mapv (fn [col [u v]]
                          (let [reaction (pi-block u v)
                                u-rate (+ (* du (laplacian grid 0 row col h))
                                          (- reaction) (* feed (- 1.0 u)))
                                v-rate (+ (* dv (laplacian grid 1 row col h))
                                          reaction (* (- (+ feed kill)) v))]
                            [(+ u (* dt u-rate)) (+ v (* dt v-rate))]))
                        (range (count cells)) cells))
                (range (count grid)) grid))
        (simulate [initial parameters steps]
          (nth (iterate #(gray-scott-step % parameters) initial) steps))]
  (let [size 24
        initial (mapv (fn [row]
                        (mapv (fn [col]
                                (if (and (<= 9 row 14) (<= 9 col 14))
                                  [0.5 0.25]
                                  [1.0 0.0]))
                              (range size)))
                      (range size))
        parameters {:du 0.16 :dv 0.08 :feed 0.036 :kill 0.060 :h 1.0}
        coarse (simulate initial (assoc parameters :dt 0.2) 50)
        fine (simulate initial (assoc parameters :dt 0.1) 100)
        squared-errors (map (fn [a b] (mapv #(* % %) (map - a b)))
                            (mapcat identity coarse) (mapcat identity fine))
        [u-error v-error] (reduce #(mapv + %1 %2) squared-errors)
        cells (* size size)]
    {:final-time 10.0
     :u-mse (/ u-error cells)
     :v-mse (/ v-error cells)}))""",
        "fea_key": "hydrogen",
        "fea_note": "临氢与空气环境下的伸长率差异可用于量化氢脆。Gray–Scott 演示仅用来理解反应和扩散的竞争。"
    },
    {
        "id": "2.6", "topic": 2, "day": "专题二 · Day 5 上午",
        "title": "DeepONet 神经算子（Branch × Trunk 算子学习）",
        "lead": "DeepONet 的分支网络读取载荷在传感点的值，主干网络读取查询坐标。两组输出的内积给出该位置的响应。判断泛化能力时，应留出完整的载荷函数。",
        "kernel": "deeponet_operator", "animated": False,
        "formula": r"\begin{aligned}\mathbf f&=\bigl(f(x_1),\ldots,f(x_m)\bigr),\\[3pt] G_\theta(f)(y)&=\bigl\langle\mathbf b(\mathbf f),\mathbf t(y)\bigr\rangle+b_0\\[3pt] &=\sum_{k=1}^{p}b_k(\mathbf f)\,t_k(y)+b_0.\end{aligned}",
        "sliders": [
            ["一阶模态载荷幅值 a₁", -2.0, 2.0, 0.05, 1.4, -1.2],
            ["二阶反对称荷载 a₂", -2.0, 2.0, 0.05, 0.6, 1.8],
            ["三阶高频荷载 a₃", -2.0, 2.0, 0.05, -0.4, 1.2]
        ],
        "guide": "逐一改变三个载荷模态。为何同幅高频分量对简支梁挠度的贡献更小？考虑四阶导数带来的频率因子。",
        "syllabus": [
            "用 Clojure 构造固定分支与主干，复核载荷到挠度的算子",
            "DeepONet 奠基论文（Nature Machine Intelligence 2021）：泛函逼近定理与算子范式",
            "Branch Net（输入函数传感器采样编码）× Trunk Net（输出查询坐标基函数）内积架构",
            "Physics-Informed DeepONet（Science Advances）以及与 PINN、FNO/PINO 的角色边界"
        ],
        "code": """;; Clojure · 2.6 DeepONet 的 Branch × Trunk 内积 · fem-ai.algo.topic2
(letfn [(dot [a b] (reduce + (map * a b)))]
  (let [length 1.0
        ei 1.0
        modes [1 2 3]
        sensor-count 9
        sensors (mapv #(/ (* length %) (inc sensor-count)) (range 1 (inc sensor-count)))
        wave-number #(/ (* % Math/PI) length)
        basis (fn [k x] (Math/sin (* (wave-number k) x)))
        ;; 固定线性 Branch 从传感值投影到载荷模态，再乘以各模态的柔度。
        branch (fn [samples]
                 (mapv (fn [k]
                         (/ (* (/ 2.0 (inc sensor-count))
                               (dot samples (map #(basis k %) sensors)))
                            (* ei (Math/pow (wave-number k) 4.0))))
                       modes))
        trunk (fn [y] (mapv #(basis % y) modes))
        bias 0.0
        operator (fn [input]
                   (let [coefficients (branch (mapv input sensors))]
                     (fn [y] (+ (dot coefficients (trunk y)) bias))))
        load (fn [x] (dot [1.4 0.6 -0.4] (trunk x)))
        deflection (operator load)]
    (mapv (fn [y] {:y y :deflection (deflection y)}) [0.0 0.25 0.5 0.75 1.0])))""",
        "fea_key": "yield_locus",
        "fea_note": "把各向异性参数视为输入，把整个屈服轨迹视为输出。验证算子时可留出一组完整的材料参数。"
    },
    {
        "id": "2.7", "topic": 2, "day": "专题二 · Day 5 下午",
        "title": "多模型 Codex 科研协作闭环 & 量子计算入门（Bloch 球）",
        "lead": "用 Codex 编写门矩阵后，可用归一性和连续两次施门的结果复核代码。Bloch 球上，极角决定计算基测量概率，方位角记录相对相位。双缝条纹则展示了相位如何改变干涉。",
        "kernel": "codex_quantum_bloch", "animated": True,
        "formula": r"\begin{aligned}|\psi\rangle&=\cos\!\left(\frac{\theta}{2}\right)|0\rangle+e^{i\phi}\sin\!\left(\frac{\theta}{2}\right)|1\rangle,\\[3pt] P(x)&=\bigl|\psi_1(x)+e^{i\Delta}\psi_2(x)\bigr|^2.\end{aligned}",
        "sliders": [
            ["制备极角 θ (°)", 0, 180, 0.01, 90, 180],
            ["制备相位角 φ (°)", 0, 360, 0.01, 45, 180],
            ["双缝相对相位差 Δ (rad)", 0.0, 6.28, 0.01, 0.0, 3.14]
        ],
        "guide": "重置后依次施加 H、Z、H，每一步的 P(1) 是多少？拖动球面只改变视角。再把双缝相位调至 π，中央亮纹如何变化？",
        "syllabus": [
            "DeepSeek / ChatGPT / Codex 科研分工：椭圆/抛物 PDE 代码生成、Debug 与修改复现",
            "可追踪 Codex 科研协作闭环：文献对照 → 基线最小修改 → 图表核验 → 论文方法段",
            "量子计算基础讨论（局部性、概率命题、邱奇-图灵命题）与双缝干涉几率幅",
            "量子比特（Qubit）、Bloch 球几何表示与单/双比特量子门（H, X, Y, Z, CNOT）电路"
        ],
        "code": """;; Clojure · 2.7 Codex 闭环复核、量子门与 Bloch 球 · fem-ai.algo.topic2
;; 复数以 [实部 虚部] 表示，态向量为 [α β]。
(letfn [(complex+ [[a b] [c d]] [(+ a c) (+ b d)])
        (complex* [[a b] [c d]] [(- (* a c) (* b d)) (+ (* a d) (* b c))])
        (conjugate [[a b]] [a (- b)])
        (complex-dot [a b] (reduce complex+ (map complex* a b)))
        (apply-gate [gate state] (mapv #(complex-dot % state) gate))
        (prepare [theta phi]
          (let [s (Math/sin (/ theta 2.0))]
            [[(Math/cos (/ theta 2.0)) 0.0]
             [(* s (Math/cos phi)) (* s (Math/sin phi))]]))
        (norm-squared [[a b]] (+ (* a a) (* b b)))
        (measure [[alpha beta :as state]]
          (let [[p0 p1 :as born] (mapv norm-squared state)
                [real imag] (complex* (conjugate alpha) beta)]
            {:state state :born born :bloch [(* 2.0 real) (* 2.0 imag) (- p0 p1)]}))
        (close? [a b]
          (every? #(< (abs %) 1.0e-12) (map - (flatten a) (flatten b))))]
  (let [zero [0.0 0.0], one [1.0 0.0], minus-one [-1.0 0.0]
        h (/ 1.0 (Math/sqrt 2.0))
        H [[[h 0.0] [h 0.0]] [[h 0.0] [(- h) 0.0]]]
        X [[zero one] [one zero]]
        Y [[zero [0.0 -1.0]] [[0.0 1.0] zero]]
        Z [[one zero] [zero minus-one]]
        gates {:H H :X X :Y Y :Z Z}
        basis [[one zero] [zero one]]
        state (prepare (/ Math/PI 2.0) (/ Math/PI 4.0))
        step (fn [state gate] (apply-gate gate state))
        sequence-states (reductions step (first basis) [H Z H])]
    ;; 用计算基复核每个门的列正交归一，再检查 HZH = X。
    (assert (every? (fn [gate]
                      (let [[a b] (mapv #(apply-gate gate %) basis)]
                        (and (close? (complex-dot (map conjugate a) a) one)
                             (close? (complex-dot (map conjugate b) b) one)
                             (close? (complex-dot (map conjugate a) b) zero))))
                    (vals gates)))
    (assert (every? #(close? (reduce step % [H Z H]) (apply-gate X %)) basis))
    {:prepared (measure state)
     :after-gate (update-vals gates #(measure (apply-gate % state)))
     :hzh-sequence (mapv measure sequence-states)}))""",
        "fea_key": "biaxial_3d",
        "fea_note": "用独立双轴算例练习科研复核。比较采样峰值与汇总值，并检查采样是否覆盖了求解器的峰值时刻。"
    },

    # ===================== TOPIC 3 (Days 1-4 -> 5 Chapters) =====================
    {
        "id": "3.1", "topic": 3, "day": "专题三 · Day 1 全天",
        "title": "混凝土抗压强度预测：正则化线性模型、KNN 与 SVR",
        "lead": "混凝土强度随水灰比非线性变化。用同一数据划分比较 Ridge、Lasso、KNN 和 SVR，标准化只在训练折上拟合，避免测试数据泄漏。",
        "kernel": "concrete_reg_knn_svr", "animated": False,
        "formula": r"\begin{aligned} \text{Elastic Net:}\;& \min_{\beta_0,\boldsymbol{\beta}}\ \lVert\mathbf{y}-\beta_0\mathbf{1}-X\boldsymbol{\beta}\rVert_2^2+\alpha\left[\frac{1-\rho}{2}\lVert\boldsymbol{\beta}\rVert_2^2+\rho\lVert\boldsymbol{\beta}\rVert_1\right] \\[4pt] \text{Abrams:}\;& f_c(w,t)=\beta(t)\,f_{28}\,B^{w_0-w} \end{aligned}",
        "sliders": [
            ["正则化强度 α (Ridge/Lasso)", 0.0, 10.0, 0.1, 2.0, 7.5],
            ["KNN 邻域样本数 K", 1, 20, 1, 5, 16],
            ["预测模型 (0=SVR 1=Ridge 2=Lasso 3=KNN)", 0, 3, 1, 0, 2]
        ],
        "guide": "提高 Lasso 惩罚后，哪些系数先归零？再增加 KNN 邻居数，水灰比较低处的曲率怎样变化？",
        "syllabus": [
            "混凝土抗压强度监督回归建模、UCI 数据库清洗、缺失值检查与 Z-Score 标准化",
            "线性回归、损失函数、过拟合与正则化家族：OLS / Ridge / Lasso / ElasticNet",
            "K 近邻（KNN）：欧氏距离、标准化必要性与最优 K 值偏差-方差权衡",
            "支持向量回归（SVR）：ε-不敏感带、支持向量、多项式/RBF 核函数与 R²/MAE/MSE/RMSE 评价"
        ],
        "code": """;; Clojure · 3.1 Abrams–Bolomey、坐标下降与 RBF-SVR
(letfn [(square [x] (* x x))
        (mean [xs] (/ (reduce + xs) (double (count xs))))
        (dot [xs ys] (reduce + (map * xs ys)))
        (empirical-strength [wc age]
          (let [maturity (Math/exp (* 0.25 (- 1.0 (Math/sqrt (/ 28.0 age)))))
                baseline (* 45.0 maturity)]
            {:abrams (* baseline (Math/pow 8.0 (- 0.45 wc)))
             :bolomey (* baseline (/ (- (/ wc) 0.5) (- (/ 0.45) 0.5)))}))
        (fit-scaler [rows]
          (let [columns (apply mapv vector rows)
                centers (mapv mean columns)
                scales (mapv (fn [column center]
                               (max 1e-12 (Math/sqrt (mean (map #(square (- % center)) column)))))
                             columns centers)]
            (fn [row] (mapv / (mapv - row centers) scales))))
        (fit-elastic-net [rows targets alpha rho]
          (let [columns (apply mapv vector rows)
                response-mean (mean targets)
                initial [(mapv (constantly 0.0) columns)
                         (mapv #(- % response-mean) targets)]
                ;; 训练特征已中心化，截距为目标均值。
                update-coordinate
                (fn [[weights residuals] j]
                  (let [column (columns j)
                        old-weight (weights j)
                        norm-squared (dot column column)
                        score (+ (dot column residuals) (* old-weight norm-squared))
                        threshold (* 0.5 alpha rho)
                        shrunk (* (Math/signum (double score))
                                  (max 0.0 (- (abs score) threshold)))
                        weight (/ shrunk (+ norm-squared (* 0.5 alpha (- 1.0 rho)) 1e-12))
                        delta (- weight old-weight)]
                    [(assoc weights j weight)
                     (mapv #(- %1 (* delta %2)) residuals column)]))
                [weights _] (reduce update-coordinate initial
                                    (apply concat (repeat 80 (range (count columns)))))]
            {:weights weights
             :predict (fn [row] (+ response-mean (dot weights row)))}))
        (distance-squared [x y] (reduce + (map #(square (- %1 %2)) x y)))
        (fit-rbf-svr [rows targets gamma epsilon penalty]
          (let [kernel (fn [x y] (Math/exp (* (- gamma) (distance-squared x y))))
                gram (mapv (fn [x] (mapv #(kernel x %) rows)) rows)
                n (count rows)
                lambda (/ 1.0 (* penalty n))
                ;; 在核空间做批量次梯度更新，偏置项不参与正则化。
                step (fn [[coefficients bias] iteration]
                       (let [rate (/ 2.0 (Math/sqrt (+ 1.0 (* 0.01 iteration))))
                             directions
                             (mapv (fn [target kernel-row]
                                     (let [error (- target (+ bias (dot coefficients kernel-row)))]
                                       (if (> (abs error) epsilon)
                                         (Math/signum (double error))
                                         0.0)))
                                   targets gram)]
                         [(mapv (fn [coefficient direction]
                                  (+ (* (- 1.0 (* rate lambda)) coefficient)
                                     (* (/ rate n) direction)))
                                coefficients directions)
                          (+ bias (* rate (mean directions)))]))
                [coefficients bias] (reduce step [(vec (repeat n 0.0)) (mean targets)]
                                            (range 800))]
            (fn [row] (+ bias (dot coefficients (map #(kernel row %) rows))))))
        (knn [rows targets k row]
          (->> (map vector rows targets)
               (sort-by (fn [[x _]] (distance-squared row x)))
               (take k)
               (map second)
               mean))]
  (let [samples (vec (for [wc [0.32 0.39 0.46 0.53 0.60 0.67]
                           age [7 14 28 56]
                           nuisance [-1.0 1.0]
                           :let [target (:abrams (empirical-strength wc age))]]
                       [[wc age nuisance] target]))
        holdout? (fn [[wc age]] (and (= age 14) (> wc 0.32)))
        train (filterv (comp complement holdout? first) samples)
        test (filterv (comp holdout? first) samples)
        scale (fit-scaler (mapv first train))
        rows (mapv (comp scale first) train)
        targets (mapv second train)
        ridge (fit-elastic-net rows targets 2.0 0.0)
        lasso (fit-elastic-net rows targets 2.0 1.0)
        elastic-net (fit-elastic-net rows targets 2.0 0.5)
        svr (fit-rbf-svr rows targets 0.15 0.6 50.0)
        regressors {:ridge (:predict ridge)
                    :lasso (:predict lasso)
                    :elastic-net (:predict elastic-net)
                    :knn #(knn rows targets 3 %)
                    :rbf-svr svr}
        rmse (fn [predict]
               (Math/sqrt (mean (map (fn [[row target]] (square (- target (predict (scale row)))))
                                     test))))]
    #:fem-ai.algo.topic3{:reference-mpa (empirical-strength 0.45 28)
                        :at-wc-0.60-mpa (empirical-strength 0.60 28)
                        :lasso-weights (:weights lasso)
                        :elastic-net-weights (:weights elastic-net)
                        :holdout-rmse-mpa (into {} (map (fn [[model predict]] [model (rmse predict)]))
                                                regressors)}))""",
        "fea_key": "compression_2d",
        "fea_note": "压缩载荷换算为名义应力需要初始截面积。此试样作为计算流程示例，不能直接用作混凝土训练标签。"
    },
    {
        "id": "3.2", "topic": 3, "day": "专题三 · Day 2 全天",
        "title": "再生骨料混凝土（RAC）与 6 大 Boosting / Stacking 集成竞技场",
        "lead": "再生骨料的吸水率与界面状态都会影响强度。用示例曲线分离取代率和水灰比的作用，再比较并行建树与逐轮修正残差的预测方式。",
        "kernel": "rac_ensemble_boosting", "animated": False,
        "formula": r"\begin{aligned} \text{RAC:}\;& f_c(r)=f_{c,0}\left(1-0.26r+0.04r^2\right) \\[4pt] \text{Boosting:}\;& F_m(\mathbf{x})=F_{m-1}(\mathbf{x})+\eta\,h_m(\mathbf{x}) \end{aligned}",
        "sliders": [
            ["再生骨料取代率 RAC (%)", 0, 100, 5, 50, 100],
            ["水灰比 W/C", 0.30, 0.65, 0.01, 0.44, 0.56],
            ["标准养护龄期 Age (天)", 3, 90, 1, 28, 7]
        ],
        "guide": "固定水灰比，把取代率从零调至 100%。峰值和峰后斜率各如何变化？跨骨料来源验证时应如何分组？",
        "syllabus": [
            "决策树、Bagging、Random Forest 与 ExtraTrees（极端随机树）降方差机制",
            "再生骨料混凝土（RAC）吸水率、旧砂浆界面过渡区特性与数据库预处理",
            "6 大 Boosting 模型演进：AdaBoost / GBDT / XGBoost / LightGBM / CatBoost / HistGBDT",
            "Stacking 多层异质集成融合与 UCI + 再生骨料双库 R² / RMSE 性能横评"
        ],
        "code": """;; Clojure · 3.2 RAC 残差 GBDT 与折外 Stacking
(letfn [(square [x] (* x x))
        (mean [xs] (/ (reduce + xs) (double (count xs))))
        (dot [xs ys] (reduce + (map * xs ys)))
        (rac-prior [[replacement wc]]
          (* 45.0 (Math/pow 8.0 (- 0.45 wc))
             (+ 1.0 (* -0.26 replacement) (* 0.04 (square replacement)))))
        (fit-prior [samples]
          (let [offset (mean (map (fn [{:keys [row mpa]}] (- mpa (rac-prior row))) samples))]
            (fn [row] (+ offset (rac-prior row)))))
        (leaf-loss [samples]
          (let [center (mean (map second samples))]
            (reduce + (map (fn [[_ residual]] (square (- residual center))) samples))))
        (fit-tree [samples depth]
          (let [leaf (constantly (mean (map second samples)))]
            (if (or (zero? depth) (< (count samples) 4))
              leaf
              (let [splits
                    (for [feature (range (count (ffirst samples)))
                          :let [values (sort (distinct (map #(get-in % [0 feature]) samples)))]
                          [a b] (partition 2 1 values)
                          :let [threshold (* 0.5 (+ a b))
                                left? (fn [row] (<= (row feature) threshold))
                                left (filterv (comp left? first) samples)
                                right (filterv (comp (complement left?) first) samples)]]
                      {:left? left? :left left :right right
                       :loss (+ (leaf-loss left) (leaf-loss right))})
                    {:keys [left? left right]} (first (sort-by :loss splits))]
                (if left?
                  (let [predict-left (fit-tree left (dec depth))
                        predict-right (fit-tree right (dec depth))]
                    (fn [row] (if (left? row) (predict-left row) (predict-right row))))
                  leaf)))))
        (fit-gbdt [samples rounds rate]
          (let [base (mean (map :mpa samples))]
            (reduce (fn [predict _]
                      (let [residuals (mapv (fn [{:keys [row mpa]}] [row (- mpa (predict row))]) samples)
                            tree (fit-tree residuals 2)]
                        (fn [row] (+ (predict row) (* rate (tree row))))))
                    (constantly base) (range rounds))))
        (fit-base-models [samples]
          (let [predict-prior (fit-prior samples)
                predict-gbdt (fit-gbdt samples 28 0.18)]
            (fn [row] [(predict-prior row) (predict-gbdt row)])))
        (fit-meta [oof ridge]
          ;; 两列预测的岭回归正规方程，截距不惩罚。
          (let [[p q] (apply mapv vector (map :predictions oof))
                targets (map :mpa oof)
                p-mean (mean p)
                q-mean (mean q)
                target-mean (mean targets)
                x (mapv #(- % p-mean) p)
                z (mapv #(- % q-mean) q)
                y (mapv #(- % target-mean) targets)
                a (+ ridge (dot x x))
                b (dot x z)
                d (+ ridge (dot z z))
                u (dot x y)
                v (dot z y)
                determinant (- (* a d) (square b))
                w-p (/ (- (* d u) (* b v)) determinant)
                w-q (/ (- (* a v) (* b u)) determinant)]
            (fn [[p q]] (+ target-mean (* w-p (- p p-mean)) (* w-q (- q q-mean))))))
        (rmse [samples predict]
          (Math/sqrt (mean (map (fn [{:keys [row mpa]}] (square (- mpa (predict row)))) samples))))]
  (let [samples (vec (for [source (range 6)
                           replacement [0.0 0.25 0.5 0.75 1.0]
                           wc [0.34 0.43 0.52 0.61]
                           :let [row [replacement (+ wc (* 0.003 source))]
                                 mpa (+ (rac-prior row)
                                        (* (- source 2.5) 0.25)
                                        (* 2.0 replacement (Math/sin (* 8.0 wc))))]]
                       {:source source :row row :mpa mpa}))
        training (filterv #(< (:source %) 4) samples)
        holdout (filterv #(>= (:source %) 4) samples)
        ;; 同来源整组留出，融合器只接触折外基模型预测。
        oof (vec (for [source (range 4)
                       :let [predict (fit-base-models (filterv #(not= source (:source %)) training))]
                       {sample-source :source :keys [row mpa]} training
                       :when (= source sample-source)]
                   {:predictions (predict row) :mpa mpa}))
        meta-predict (fit-meta oof 4.0)
        predict-base (fit-base-models training)
        predict-stack (comp meta-predict predict-base)]
    #:fem-ai.algo.topic3{:holdout-rmse-mpa {:rac-prior (rmse holdout (comp first predict-base))
                                           :gbdt (rmse holdout (comp second predict-base))
                                           :stacking (rmse holdout predict-stack)}
                        :stacking-mpa (predict-stack [0.50 0.44])}))""",
        "fea_key": "compression_2d",
        "fea_note": "关注压缩加载过程的刚度变化。要检验再生骨料效应，还需不同取代率的配套试验。"
    },
    {
        "id": "3.3", "topic": 3, "day": "专题三 · Day 3 全天",
        "title": "无损检测（NDT）MLP 预测、SHAP 可解释性与 Optuna 贝叶斯调参",
        "lead": "超声波速与配方共同影响模型预测。Optuna 在训练集内部选择超参数，SHAP 则把单个预测相对背景均值的变化分摊到特征。归因依赖背景样本，不能直接推断因果。",
        "kernel": "ndt_mlp_shap_optuna", "animated": False,
        "formula": r"\begin{aligned} \text{SHAP:}\;& f(\mathbf{x})=\mathbb{E}[f(\mathbf{X})]+\sum_{j=1}^{p}\phi_j(\mathbf{x}) \\[4pt] \text{Optuna TPE:}\;& \theta^\star=\operatorname*{arg\,max}_{\theta}\frac{\ell(\theta)}{g(\theta)} \end{aligned}",
        "sliders": [
            ["水灰比 W/C", 0.30, 0.65, 0.01, 0.42, 0.58],
            ["养护龄期 Age (天)", 3, 90, 1, 28, 7],
            ["超声纵波声速 UPV (km/s)", 3.2, 4.9, 0.05, 4.45, 3.55],
            ["Optuna 贝叶斯试验轮次", 5, 60, 1, 35, 10]
        ],
        "guide": "降低超声波速时，哪项贡献改变了符号？把基线和所有贡献相加，能否还原预测值？",
        "syllabus": [
            "MLP 神经网络反向传播、小样本混凝土正则化与防过拟合实践",
            "无损检测（回弹值 + 超声波声速 UPV）与混凝土强度融合建模",
            "SHAP 可解释性分析：全局特征重要性、单样本 Waterfall 瀑布图与特征交互方向",
            "Optuna 贝叶斯优化（TPE 代理模型 + 采集函数）对比 Grid Search / Random Search 调优 SVM/Boosting"
        ],
        "code": """;; Clojure · 3.3 SonReb、MLP、精确 Shapley 与 TPE
(letfn [(square [x] (* x x))
        (mean [xs] (/ (reduce + xs) (double (count xs))))
        (dot [xs ys] (reduce + (map * xs ys)))
        (sonreb [[upv rebound wc age]]
          (* 37.0 (Math/pow (/ upv 4.1) 2.45) (Math/pow (/ rebound 38.0) 1.25)
             (Math/pow (/ 0.48 wc) 0.42) (Math/pow (/ age 28.0) 0.12)))
        (hidden [[upv rebound wc age]]
          (let [velocity (- upv 4.1)
                hardness (/ (- rebound 38.0) 10.0)
                water (* 5.0 (- 0.48 wc))
                maturity (Math/log (/ age 28.0))]
            (mapv #(max 0.0 %) [(+ velocity hardness) (+ water velocity)
                               (- maturity) (+ 0.2 hardness water)])))
        (fit-mlp [samples lambda]
          ;; 固定 ReLU 隐层，训练线性输出层来校正 SonReb 残差。
          (let [features (mapv (comp #(into [1.0] %) hidden first) samples)
                targets (mapv (fn [[row mpa]] (- mpa (sonreb row))) samples)
                columns (apply mapv vector features)
                update-weights
                (fn [weights]
                  (let [errors (mapv #(- (dot weights %1) %2) features targets)
                        gradient (mapv (fn [column] (mean (map * column errors))) columns)
                        penalty (assoc (mapv #(* lambda %) weights) 0 0.0)]
                    (mapv #(- %1 (* 0.15 (+ %2 %3))) weights gradient penalty)))
                weights (nth (iterate update-weights [0.0 0.0 0.0 0.0 0.0]) 160)]
            (fn [row] (+ (sonreb row) (dot weights (into [1.0] (hidden row)))))))
        (shapley [predict background row]
          (let [n (count row)
                features (range n)
                masks (range (bit-shift-left 1 n))
                values (mapv (fn [mask]
                               (predict (mapv #(if (bit-test mask %) (row %) (background %)) features)))
                             masks)
                factorials (vec (reductions *' 1 (range 1 (inc n))))]
            {:baseline (values 0)
             :contributions
             (mapv (fn [j]
                     (reduce + (for [mask masks :when (not (bit-test mask j))
                                     :let [size (Long/bitCount mask)
                                           weight (/ (* (factorials size) (factorials (- n size 1)))
                                                     (factorials n))]]
                                 (* weight (- (values (bit-set mask j)) (values mask))))))
                   features)}))
        (parzen [candidates observations]
          ;; 固定带宽高斯核，离散归一化，并用均匀底密度避免零概率。
          (let [masses (mapv (fn [x]
                               (+ 0.01 (mean (map #(Math/exp (* -0.5 (square (/ (- x %) 0.55))))
                                                  observations))))
                             candidates)
                total (reduce + masses)]
            (mapv #(/ % total) masses)))
        (tpe-suggest [grid trials uniforms]
          (let [ranked (sort-by :validation-mse trials)
                [better rest-trials] (split-at (max 2 (quot (count trials) 3)) ranked)
                tried (set (map :log-lambda trials))
                candidates (filterv (complement tried) grid)
                l (parzen candidates (map :log-lambda better))
                g (parzen candidates (map :log-lambda rest-trials))
                cumulative (vec (reductions + l))
                drawn (map (fn [u]
                             (or (first (keep-indexed #(when (> %2 u) %1) cumulative))
                                 (dec (count candidates))))
                           uniforms)
                best (apply max-key #(/ (l %) (g %)) drawn)]
            (candidates best)))]
  (let [samples (vec (for [upv [3.6 3.9 4.2 4.5 4.8]
                           rebound [31.0 36.0 41.0]
                           age [7.0 28.0 56.0]
                           :let [wc (+ 0.38 (* 0.02 (mod (+ (long rebound) (long age)) 5)))
                                 row [upv rebound wc age]
                                 mpa (+ (sonreb row) (* 3.0 (max 0.0 (+ (- upv 4.1) (* 5.0 (- 0.48 wc)))))
                                        (* -0.8 (max 0.0 (Math/log (/ 28.0 age)))))]]
                       [row mpa]))
        validation? (fn [[[upv _ _ _] _]] (= 3.9 upv))
        training (filterv (complement validation?) samples)
        validation (filterv validation? samples)
        evaluate (fn [log-lambda]
                   (let [predict (fit-mlp training (Math/pow 10.0 log-lambda))]
                     {:log-lambda log-lambda
                      :validation-mse (mean (map (fn [[row mpa]] (square (- mpa (predict row))))
                                                 validation))}))
        grid (mapv #(/ % 4.0) (range -16 5))
        ;; 固定伪随机序列保证采样可复算。
        uniforms (map #(/ % 2147483647.0)
                      (rest (iterate #(mod (* 16807 %) 2147483647) 17)))
        trials (reduce (fn [history draws] (conj history (evaluate (tpe-suggest grid history draws))))
                       (mapv evaluate [-4.0 -2.0 -1.0 1.0])
                       (take 6 (partition 12 uniforms)))
        best (apply min-key :validation-mse trials)
        predict (fit-mlp samples (Math/pow 10.0 (:log-lambda best)))
        row [4.45 41.0 0.42 7.0]
        {:keys [baseline contributions]} (shapley predict [4.1 38.0 0.48 28.0] row)]
    #:fem-ai.algo.topic3{:sonreb-mpa (sonreb row)
                        :mlp-mpa (predict row)
                        :baseline-mpa baseline
                        :shapley-mpa (zipmap [:upv :rebound :wc :age] contributions)
                        :reconstructed-mpa (+ baseline (reduce + contributions))
                        :tpe-trials trials
                        :best-trial best}))""",
        "fea_key": "bayesian_al",
        "fea_note": "比较后验区间与下一次试验推荐。材料许用值的主动补测与预测模型的超参数优化使用不同目标。"
    },
    {
        "id": "3.4", "topic": 3, "day": "专题三 · Day 4 上午",
        "title": "探地雷达 1D-CNN 缺陷识别、微观 2D-CNN 与水化热 LSTM",
        "lead": "雷达缺陷识别关心回波出现的局部时间窗，水化热预测则依赖较长的温度历史。前者用一维卷积提取局部模式，后者用 LSTM 门控记忆累积信息。",
        "kernel": "gpr_radar_cnn_lstm", "animated": False,
        "formula": r"\begin{aligned} \text{1D-CNN:}\;& a[n]=\operatorname{ReLU}\!\left(\sum_k w[k]\,s[n-k]\right) \\[4pt] \text{LSTM:}\;& c_t=f_t\odot c_{t-1}+i_t\odot\tilde{c}_t \end{aligned}",
        "sliders": [
            ["钢筋保护层深度 (cm)", 8, 28, 1, 16, 24],
            ["内部空洞缺陷强度", 0.0, 1.0, 0.05, 0.65, 0.0],
            ["浇筑环境温度 (°C)", 10, 35, 1, 22, 32]
        ],
        "guide": "增加空洞反射强度，卷积激活峰移位了吗？对比温升与降温阶段的误差，哪一段更需要长时记忆？",
        "syllabus": [
            "深度学习基础与 Clojure 卷积、激活和显式梯度",
            "1D-CNN 处理探地雷达（GPR）电磁波信号表征钢筋与内部空洞缺陷",
            "2D-CNN 图像卷积池化原理（MNIST 入门 → 混凝土微观孔隙/骨料图像表征）",
            "RNN 与 LSTM 门控记忆单元处理大体积混凝土水化热长时温度序列预测"
        ],
        "code": """;; Clojure · 3.4 GPR 双程走时、CNN、Grad-CAM 与水化热 LSTM
(letfn [(dot [xs ys] (reduce + (map * xs ys)))
        (relu [x] (max 0.0 x))
        (sigmoid [x] (/ 1.0 (+ 1.0 (Math/exp (- x)))))
        (gpr-time-ns [x center depth relative-permittivity]
          (let [velocity (/ 0.299792458 (Math/sqrt relative-permittivity))]
            (/ (* 2.0 (Math/hypot (- x center) depth)) velocity)))
        (echo-activations [trace weights]
          (let [radius (quot (count weights) 2)
                padded (concat (repeat radius 0.0) trace (repeat radius 0.0))]
            (mapv #(relu (dot weights %)) (partition (count weights) 1 padded))))
        (conv2d [image kernel]
          (let [height (count kernel)
                width (count (first kernel))]
            (mapv (fn [rows]
                    (apply mapv (fn [& windows] (relu (reduce + (map dot kernel windows))))
                           (map #(partition width 1 %) rows)))
                  (partition height 1 image))))
        (grad-cam [image kernels class-weights]
          ;; 卷积 → ReLU → 全局平均池化 → 线性类得分。
          (let [activations (mapv #(conv2d image %) kernels)
                channels (mapv #(vec (mapcat identity %)) activations)
                patch-count (count (first channels))
                score (dot class-weights (map #(/ (reduce + %) patch-count) channels))
                ;; 每个空间位置的类得分梯度为 w_k / patch-count。
                channel-weights (mapv #(/ % patch-count) class-weights)
                heatmap (apply mapv (fn [& rows]
                                      (apply mapv (fn [& pixels] (relu (dot channel-weights pixels))) rows))
                               activations)]
            {:class-score score :heatmap heatmap}))
        (lstm-step [[cell hidden] [heat-input ambient-offset]]
          ;; 单单元 LSTM，输入为归一化热源和环境温差，权重固定。
          (let [inputs [heat-input ambient-offset hidden]
                forget (sigmoid (+ 1.7 (dot [0.2 0.3 0.6] inputs)))
                input (sigmoid (+ 0.3 (dot [1.2 0.0 0.2] inputs)))
                output (sigmoid (+ 0.8 (dot [0.3 0.2 0.4] inputs)))
                candidate (Math/tanh (dot [1.1 0.35 0.15] inputs))
                next-cell (+ (* forget cell) (* input candidate))]
            [next-cell (* output (Math/tanh next-cell))]))]
  (let [time-ns (fn [x] (gpr-time-ns x 0.60 0.16 12.96))
        dt-ns 0.2
        times (mapv #(* dt-ns %) (range 60))
        template [-0.3 0.25 1.0 0.25 -0.3]
        echo-samples (zipmap (range -2 3) template)
        arrivals [[1.0 (Math/round (/ (time-ns 0.60) dt-ns))]
                  [0.45 (Math/round (/ 7.2 dt-ns))]]
        trace (mapv (fn [n] (reduce + (for [[scale center] arrivals]
                                        (* scale (get echo-samples (- n center) 0.0)))))
                    (range (count times)))
        activations (echo-activations trace template)
        peak (apply max-key activations (range (count activations)))
        image [[0.8 0.8 0.7 0.7]
               [0.8 0.1 0.2 0.7]
               [0.7 0.2 0.1 0.8]
               [0.7 0.7 0.8 0.8]]
        filters [[[1.0 -1.0] [1.0 -1.0]]
                 [[1.0 1.0] [-1.0 -1.0]]]
        hours (range 0 73 6)
        inputs (mapv (fn [hour] [(Math/exp (- (/ hour 16.0))) -0.1]) (rest hours))
        states (reductions lstm-step [0.0 0.0] inputs)]
    #:fem-ai.algo.topic3{:gpr-hyperbola-ns (mapv (fn [x] [x (time-ns x)]) [0.2 0.4 0.6 0.8 1.0])
                        :cnn-peak-ns (times peak)
                        :microstructure-grad-cam (grad-cam image filters [1.2 0.7])
                        :hydration-hour-and-celsius
                        (mapv (fn [hour [_ hidden]] [hour (+ 22.0 (* 45.0 hidden))]) hours states)}))""",
        "fea_key": "thermal_3d",
        "fea_note": "热力试样展示温度梯度。训练水化热模型还需要混凝土传感器的温度时间序列。"
    },
    {
        "id": "3.5", "topic": 3, "day": "专题三 · Day 4 下午",
        "title": "混凝土弹性波动方程 PINN 与内部缺陷波速无损反演",
        "lead": "用一维标量波近似研究缺陷定位。低速区会改变回波走时，位移网络与波速网络可通过方程残差联合训练。单个测点的走时可能同时受缺陷深度和速度影响。",
        "kernel": "concrete_wave_pinn", "animated": True,
        "formula": r"\begin{aligned} \text{Wave equation:}\;& \frac{\partial^2 u}{\partial t^2}-c^2(x)\,\frac{\partial^2 u}{\partial x^2}=0 \\[4pt] \text{PINN:}\;& c_\theta(x)\approx c(x)=\sqrt{\frac{E(x)}{\rho}} \end{aligned}",
        "sliders": [
            ["内部蜂窝缺陷位置 x/L", 0.30, 0.75, 0.01, 0.55, 0.38],
            ["缺陷区模量折减 (%)", 10, 75, 1, 55, 20],
            ["波动 PDE 残差权重 λ_wave", 0.05, 2.0, 0.05, 1.0, 0.1]
        ],
        "guide": "移动缺陷并比较反射到时。若只保留一个传感器，怎样区分传播距离增加与波速降低？",
        "syllabus": [
            "PINNs 核心思想回顾：数据驱动模型 vs. 物理约束波动方程模型",
            "波动方程 PINN 复合损失构造：PDE 残差 + 边界条件 + 初始脉冲条件 + 表面传感器观测",
            "混凝土细杆近似下的纵波波速 c = √(E/ρ) 与密实度、蜂窝、空洞缺陷的物理映射",
            "基于波场观测反演非均匀波速场 c(x) 实现无损内部成像与工程论文图表表达"
        ],
        "code": """;; Clojure · 3.5 混凝土 P/S 波速、二维 FDTD 与 PINN 残差
(letfn [(square [x] (* x x))
        (wave-speeds [youngs-gpa poisson density]
          (let [specific-modulus (/ (* 1e9 youngs-gpa) density)]
            {:p (Math/sqrt (/ (* specific-modulus (- 1.0 poisson))
                             (* (+ 1.0 poisson) (- 1.0 (* 2.0 poisson)))))
             :s (Math/sqrt (/ specific-modulus (* 2.0 (+ 1.0 poisson))))}))
        (fdtd-step [previous current speed dx dt]
          (let [courant-squared (square (/ (* speed dt) dx))
                last-row (dec (count current))
                last-col (dec (count (first current)))]
            (assert (<= courant-squared 0.5))
            (mapv (fn [i row]
                    (mapv (fn [j center]
                            (if (or (zero? i) (zero? j) (= i last-row) (= j last-col))
                              0.0
                              (let [stencil (- (+ (get-in current [(dec i) j])
                                                  (get-in current [(inc i) j])
                                                  (row (dec j)) (row (inc j)))
                                               (* 4.0 center))]
                                (+ (* 2.0 center) (- (get-in previous [i j]))
                                   (* courant-squared stencil)))))
                          (range) row))
                  (range) current)))
        (pinn-residual [neurons speed [x y t]]
          ;; u(x,y,t) = Σ amplitude · tanh(kx·x + ky·y + kt·t + bias)。
          ;; 二阶导数为 tanh''(z) 乘对应输入权重的平方。
          (abs (reduce + (for [{:keys [amplitude kx ky kt bias]} neurons
                               :let [h (Math/tanh (+ (* kx x) (* ky y) (* kt t) bias))
                                     second-derivative (* -2.0 h (- 1.0 (square h)))]]
                           (* amplitude second-derivative
                              (- (square kt) (* (square speed) (+ (square kx) (square ky)))))))))]
  (let [{:keys [p s]} (wave-speeds 34.0 0.20 2400.0)
        dx 0.02
        dt 2e-6
        pulse [[0.0 0.0 0.0 0.0 0.0]
               [0.0 0.0 0.0 0.0 0.0]
               [0.0 0.0 1.0 0.0 0.0]
               [0.0 0.0 0.0 0.0 0.0]
               [0.0 0.0 0.0 0.0 0.0]]
        ;; 初速度为零时，首步增量为 (dt²/2)·u_tt。
        first-step (mapv (fn [initial trial] (mapv #(* 0.5 (+ %1 %2)) initial trial))
                         pulse (fdtd-step pulse pulse p dx dt))
        later-step (fdtd-step pulse first-step p dx dt)
        neurons (mapv (fn [[amplitude kx ky bias]]
                        {:amplitude amplitude :kx kx :ky ky :bias bias
                         :kt (* (- p) (Math/hypot kx ky))})
                      [[1.0 11.0 0.0 0.2] [0.4 6.0 8.0 -0.1]])
        points [[0.02 0.03 5e-6] [0.04 0.05 10e-6] [0.06 0.02 15e-6]]]
    #:fem-ai.algo.topic3{:p-m-per-s p :s-m-per-s s
                        :fdtd-courant (* p (/ dt dx))
                        :fdtd-u-at-2dt later-step
                        :pinn-absolute-residual (mapv #(pinn-residual neurons p %) points)
                        :pinn-residual-at-lower-speed (mapv #(pinn-residual neurons (* 0.9 p) %) points)}))""",
        "fea_key": "senb_fracture",
        "fea_note": "三点弯试样展示裂尖附近的局部场。反演波速时还需独立的动态观测，静态弯曲曲线不能替代回波。"
    }
]

EMBED_FEA = {
    "tensile_q235_3d": {
        "title": "Q235 钢结构 3D 标准拉伸试样（GB/T 228.1）",
        "kpis": [
            ["弹性模量 E", f"{REAL_FEA['tensile_q235_3d']['youngs_modulus_gpa']} GPa"],
            ["屈服强度 Rp0.2", f"{REAL_FEA['tensile_q235_3d']['yield_strength_rp02_mpa']} MPa"],
            ["峰值载荷 Fmax", f"{REAL_FEA['tensile_q235_3d']['peak_force_kn']} kN"],
            ["最大应变", f"{REAL_FEA['tensile_q235_3d']['max_strain_pct']}%"]
        ],
        "img": REAL_FEA["tensile_q235_3d"]["img"]
    },
    "biaxial_3d": {
        "title": "ISO 16842 3D 十字双轴等双轴拉伸（SS304, β=1.0）",
        "kpis": [
            ["汇总峰值载荷", f"{REAL_FEA['biaxial_3d']['peak_force_kn']} kN"],
            ["最大工程应变", f"{REAL_FEA['biaxial_3d']['max_strain_pct']}%"],
            ["加载路径数", str(len(REAL_FEA['yield_locus']['test_paths']))],
            ["等双轴强化比", f"{REAL_FEA['yield_locus']['equibiaxial_ratio']:.3f}"]
        ],
        "img": REAL_FEA["biaxial_3d"]["img"]
    },
    "thermal_3d": {
        "title": "GH4169 高温合金 650°C 热-结构全耦合三维云图",
        "kpis": [
            ["标距炉温", "650 °C (923 K)"],
            ["夹持端水冷", "23 °C (296 K)"],
            ["热-力峰值载荷", f"{REAL_FEA['thermal_3d']['peak_force_kn']} kN"],
            ["蠕变持久预测", f"{REAL_FEA['creep']['rupture_time_hr']} h"]
        ],
        "img": REAL_FEA["thermal_3d"]["img"]
    },
    "mt20_notch": {
        "title": "MT2.0 非对称双缺口+圆孔异形试样（多轴应力集中）",
        "kpis": [
            ["峰值载荷 Fmax", f"{REAL_FEA['mt20_notch']['peak_force_kn']} kN"],
            ["MT2.0 D-最优信息量", f"{REAL_FEA['identifiability_mt20']['d_optimality_score']:.2f}"],
            ["对比单轴狗骨", f"{REAL_FEA['identifiability_dogbone']['d_optimality_score']:.2f}"],
            ["多轴应变场", "拉/剪/双轴复合"]
        ],
        "img": REAL_FEA["mt20_notch"]["img"]
    },
    "senb_fracture": {
        "title": "Al-6061-T6 ASTM E1820 SENB 三点弯裂尖断裂云图",
        "kpis": [
            ["峰值载荷 Fmax", f"{REAL_FEA['senb_fracture']['peak_force_kn']} kN"],
            ["裂尖 J 积分", f"{REAL_FEA['senb_fracture']['peak_j_kj_m2']} kJ/m²"],
            ["应力强度因子 K_I", f"{REAL_FEA['senb_fracture']['peak_ki_mpa_sqrt_m']} MPa·√m"],
            ["网格策略", "裂尖局部自适应加密"]
        ],
        "img": REAL_FEA["senb_fracture"]["img"]
    },
    "compression_2d": {
        "title": "圆柱单轴受压有限元实算云图（GB/T 7314）",
        "kpis": [
            ["峰值承载力 Fmax", f"{REAL_FEA['compression_2d']['peak_force_kn']} kN"],
            ["试样规格", "Φ20 × 30 mm"],
            ["表观模量", f"{REAL_FEA['compression_2d']['youngs_modulus_gpa']} GPa"],
            ["接触特性", "支持压盘摩擦鼓胀"]
        ],
        "img": REAL_FEA["compression_2d"]["img"]
    },
    "doe_thickness": {
        "title": "本项目 MCP 厚度参数化 DOE 解析估算（2–10 mm）",
        "kpis": [
            ["扫描参数", "thickness (8 工况)"],
            ["最小峰值力", f"{REAL_FEA['doe_thickness']['min_peak_force_kn']:.1f} kN"],
            ["最大峰值力", f"{REAL_FEA['doe_thickness']['max_peak_force_kn']:.1f} kN"],
            ["量程过载点", f"{REAL_FEA['doe_thickness']['overload_count']} 个"]
        ],
        "source": "tensile_q235_3d"
    },
    "identifiability": {
        "title": "MT2.0 参数可辨识度（FIM/CRLB）实算对比",
        "kpis": [
            ["异形板 D-opt", f"{REAL_FEA['identifiability_mt20']['d_optimality_score']:.2f}"],
            ["单轴板 D-opt", f"{REAL_FEA['identifiability_dogbone']['d_optimality_score']:.2f}"],
            ["异形条件数", f"{REAL_FEA['identifiability_mt20']['condition_number']:.1f}"],
            ["单轴条件数", f"{REAL_FEA['identifiability_dogbone']['condition_number']:.2e}"]
        ],
        "source": "mt20_notch"
    },
    "bayesian_al": {
        "title": "贝叶斯虚拟许用值主动学习 & HSRC 混合迭代实算",
        "kpis": [
            ["后验 A-Basis 屈服", f"{REAL_FEA['bayesian_al']['posterior_a_basis_mpa']} MPa"],
            ["先验→后验提升", f"+{REAL_FEA['bayesian_al']['allowable_gain_mpa']} MPa"],
            ["HSRC 收敛误差", f"{REAL_FEA['hsrc']['final_rms_error_pct']}% ({REAL_FEA['hsrc']['iterations_run']}轮)"],
            ["区间收窄", f"{REAL_FEA['bayesian_al']['ci_reduction_pct']}%"]
        ],
        "source": "biaxial_3d"
    },
    "hsrc": {
        "title": "HSRC 离线迭代混合试验 + MAC 前馈逆补偿实算",
        "kpis": [
            ["首轮界面 RMS", f"{REAL_FEA['hsrc']['initial_rms_error_pct']}%"],
            ["收敛后 RMS", f"{REAL_FEA['hsrc']['final_rms_error_pct']}%"],
            ["误差降幅", f"-{REAL_FEA['hsrc']['error_reduction_pct']}%"],
            ["迭代轮次", f"{REAL_FEA['hsrc']['iterations_run']} 轮收敛"]
        ],
        "source": "tensile_q235_3d"
    },
    "creep": {
        "title": "GH4169 650°C/520 MPa 高温持久蠕变实算（GB/T 2039）",
        "kpis": [
            ["持久断裂寿命 t_r", f"{REAL_FEA['creep']['rupture_time_hr']} h"],
            ["Larson-Miller P", f"{REAL_FEA['creep']['larson_miller_p']}"],
            ["1万小时许用", f"{REAL_FEA['creep']['allowable_stress_10kh_mpa']} MPa"],
            ["推荐主机", "RDL-100-HT"]
        ],
        "source": "thermal_3d"
    },
    "hydrogen": {
        "title": "35 MPa 临氢慢应变速率拉伸（GB/T 34542）实算",
        "kpis": [
            ["伸长率氢脆 HEI", f"{REAL_FEA['hydrogen']['hei_elongation_pct']}%"],
            ["晶格溶氢浓度", f"{REAL_FEA['hydrogen']['lattice_hydrogen_ppm']} ppm"],
            ["空气→临氢伸长", f"{REAL_FEA['hydrogen']['air_elongation_pct']}% → {REAL_FEA['hydrogen']['h2_elongation_pct']}%"],
            ["推荐高压釜", "SSRT-50-H2"]
        ],
        "source": "mt20_notch"
    },
    "chaboche": {
        "title": "SS304 Chaboche 三背应力循环棘轮实算",
        "kpis": [
            ["累计棘轮应变", f"+{REAL_FEA['chaboche']['total_ratcheting_strain_pct']}%"],
            ["稳态棘轮速率", f"{REAL_FEA['chaboche']['steady_ratcheting_rate_pct_per_cycle']}%/周"],
            ["单周滞回能", f"{REAL_FEA['chaboche']['mean_hysteresis_energy_mj_per_mm3']} mJ/mm³"],
            ["安定机制", "渐进棘轮"]
        ],
        "source": "tensile_q235_3d"
    },
    "yield_locus": {
        "title": "ISO 16842 平面双轴屈服面（Hill48 vs. von Mises）",
        "kpis": [
            ["平均厚向异性 r̄", f"{REAL_FEA['yield_locus']['r_bar']:.2f}"],
            ["等双轴强化 σb/σ0", f"{REAL_FEA['yield_locus']['equibiaxial_ratio']:.3f}"],
            ["五路径最大轴力", f"{REAL_FEA['yield_locus']['max_axis_load_kn']:.1f} kN"],
            ["匹配双轴系统", "SDS-100-BIAX"]
        ],
        "source": "biaxial_3d"
    }
}

# Separate the response specimen from each chapter's analytical comparison.
for key, entry in EMBED_FEA.items():
    entry.update({k: v for k, v in REAL_FEA.get(key, {}).items()
                  if k not in ("img", "output_csv_path")})
for key in ("identifiability_mt20", "identifiability_dogbone"):
    EMBED_FEA[key] = REAL_FEA[key]

for key, entry in EMBED_FEA.items():
    if "curve" in entry and shutil.which("cwebp"):
        # Encode the original VTK export at native resolution when available.
        png = os.path.join(ROOT, "sim_data", key + ".png")
        if os.path.isfile(png):
            data = subprocess.check_output(["cwebp", "-quiet", "-q", "95", png, "-o", "-"])
            entry["img"] = "data:image/webp;base64," + base64.b64encode(data).decode()

expected = [f"{topic}.{i}" for topic, count in enumerate((8, 7, 5), 1)
            for i in range(1, count + 1)]
assert [c["id"] for c in CHAPTERS] == expected
for topic, days in enumerate((4, 5, 4), 1):
    covered = set()
    for ch in CHAPTERS:
        if ch["topic"] != topic:
            continue
        covered.update(map(int, re.findall(r"\d+", ch["day"])))
        assert len(ch["syllabus"]) == 4 and ch["guide"] and ch["formula"] and ch["lead"]
        assert ch["kernel"] in (K1, K2, K3)[topic - 1]
        entry = EMBED_FEA[ch["fea_key"]]
        assert EMBED_FEA[entry.get("source", ch["fea_key"])]["curve"]
        assert ch["code"].startswith(f";; Clojure · {ch['id']} ")
    assert covered == set(range(1, days + 1))


def render_formulas(chapters):
    """Render HTML and accessible MathML in one Node process, before writing the book."""
    renderer = """
const katex = require(process.argv[1]);
const formulas = JSON.parse(require('node:fs').readFileSync(0, 'utf8'));
const options = {displayMode: true, throwOnError: true, strict: 'error'};
const rendered = formulas.map(tex => katex.renderToString(tex, options));
process.stdout.write(JSON.stringify(rendered));
"""
    result = subprocess.check_output(
        ["node", "-e", renderer, KATEX_DIST / "katex.min.js"],
        input=json.dumps([ch["formula"] for ch in chapters]), encoding="utf-8",
    )
    for ch, markup in zip(chapters, json.loads(result), strict=True):
        if 'class="katex"' not in markup or "katex-error" in markup:
            raise ValueError(f"KaTeX failed for chapter {ch['id']}")
        ch["formula_html"] = markup


def inline_katex_css():
    css = (KATEX_DIST / "katex.min.css").read_text(encoding="utf-8")
    license_text = (KATEX_DIST.parent / "LICENSE").read_text(encoding="utf-8")

    def embed_font(match):
        data = (KATEX_DIST / match[1]).read_bytes()
        encoded = base64.b64encode(data).decode("ascii")
        return f'src:url(data:font/woff2;base64,{encoded}) format("woff2")'

    # Replace the complete src list, including the legacy WOFF and TTF fallbacks.
    css, count = re.subn(r"src:url\((fonts/[\w-]+\.woff2)\)[^;}]*", embed_font, css)
    if not count or count != css.count("@font-face") or re.search(r"url\((?!data:)", css):
        raise ValueError("Incomplete offline KaTeX font embedding")
    return f"/* KaTeX\n{license_text}*/\n{css}"


render_formulas(CHAPTERS)


def compact(obj):
    return json.dumps(obj, ensure_ascii=False, separators=(",", ":"), allow_nan=False).replace("</", "<\\/")

INTERACTIVE = r"""
const chart = $('#chart'), light = $('#light');
let specimen, cursor;
function fitCanvas(canvas, w, h) {
  const dpr = window.devicePixelRatio || 1;
  const width = Math.round(w*dpr), height = Math.round(h*dpr);
  if (canvas.width !== width || canvas.height !== height) {
    canvas.width = width;
    canvas.height = height;
  }
  const g = canvas.getContext('2d');
  g.setTransform(width/w,0,0,height/h,0,0);
  return g;
}
function drawChart() {
  const w = chart.clientWidth, h = chart.clientHeight;
  if (!specimen || !w) return;
  const g = fitCanvas(chart,w,h), data = specimen.curve;
  const peak = data.reduce((a,b) => b.force_kn > a.force_kn ? b : a);
  const xmax = Math.max(...data.map(p=>p.disp_mm)), ymax = peak.force_kn*1.1;
  const X = p => 43 + (w-65)*p.disp_mm/xmax;
  const Y = p => h-36 - (h-98)*p.force_kn/ymax;
  function line(x,y,u,v,color) {
    g.strokeStyle=color; g.beginPath(); g.moveTo(x,y); g.lineTo(u,v); g.stroke();
  }
  function label(s,x,y,color='#b5ccde',align='left') {
    g.fillStyle=color; g.textAlign=align; g.fillText(s,x,y);
  }
  g.clearRect(0,0,w,h);
  g.font='600 11px system-ui';
  g.fillStyle='#203d55'; g.fillRect(10,8,176,23);
  label('GMP-ISE  /  CSV  ·  '+data.length+' 个采样点',18,24,'#8ae7d0');
  label('载荷 / kN',12,52);
  label('位移 / mm',w-12,h-5,'#b5ccde','right');
  for(let i=0;i<=4;i++){
    const x=43+(w-65)*i/4, y=h-36-(h-98)*i/4;
    line(43,y,w-22,y,'#2a435b'); line(x,62,x,h-36,'#2a435b');
    label((ymax*i/4).toFixed(1),36,y+4,'#aac0d6','right');
    label((xmax*i/4).toFixed(3),x,h-20,'#aac0d6','center');
  }
  g.beginPath();
  data.forEach(p=>g.lineTo(X(p),Y(p)));
  g.strokeStyle='#5ce4d0'; g.lineWidth=2; g.stroke(); g.lineWidth=1;
  function dot(p,r,color){
    g.beginPath(); g.arc(X(p),Y(p),r,0,2*Math.PI); g.fillStyle=color; g.fill();
  }
  data.forEach(p=>dot(p,2,'#bcfff5'));
  dot(peak,5,'#ffbb56');
  if(cursor) {
    const distance = p=>Math.hypot(X(p)-cursor.x,Y(p)-cursor.y);
    const p = data.reduce((a,b)=>distance(a)<distance(b)?a:b);
    g.setLineDash([4,3]);
    line(43,Y(p),w-22,Y(p),'#fff'); line(X(p),62,X(p),h-36,'#fff');
    g.setLineDash([]); dot(p,4,'white');
    label(p.disp_mm.toFixed(4)+' mm  /  '+p.force_kn.toFixed(3)+' kN',w-12,52,'white','right');
  } else {
    label('采样峰值 '+peak.force_kn.toFixed(2)+' kN',w-12,52,'#ffbb56','right');
  }
}
chart.onpointermove = chart.onpointerdown = e => {
  cursor={x:e.offsetX,y:e.offsetY}; drawChart();
};
chart.onpointerleave = () => {cursor=null;drawChart()};
new ResizeObserver(drawChart).observe(chart);
$('#zoom').onclick = () => {
  const image=$('#large');
  image.src=specimen.img; image.alt=specimen.title;
  image.classList.remove('detail');
  light.showModal(); light.scrollTo(0,0);
};
$('#large').onclick = e => {
  const image=e.currentTarget;
  const x=e.offsetX/image.clientWidth, y=e.offsetY/image.clientHeight;
  if(image.classList.toggle('detail'))
    light.scrollTo(x*image.width-light.clientWidth/2,y*image.height-light.clientHeight/2);
};
$('#closeLight').onclick = () => light.close();

$('#csvBtn').onclick = () => {
  const fields=['disp_mm','force_kn','eng_strain_pct','eng_stress_mpa'];
  const rows=specimen.curve.map(point=>fields.map(k=>point[k]).join(','));
  const a=document.createElement('a');
  a.href=URL.createObjectURL(new Blob([[fields.join(','),...rows].join('\r\n')],{type:'text/csv'}));
  a.download=Object.keys(REAL_FEA).find(k=>REAL_FEA[k]===specimen)+'.csv';
  a.click();
  setTimeout(()=>URL.revokeObjectURL(a.href),1000);
};

const service = 'http://127.0.0.1:18430';
async function request(path,options,timeout) {
  const controller = new AbortController();
  const timer = setTimeout(()=>controller.abort(),timeout);
  try {
    const r=await fetch(service+path,{cache:'no-store',signal:controller.signal,...options});
    if(!r.ok) throw Error(r.status);
    return await r.json();
  } finally {clearTimeout(timer)}
}
async function health() {
  if($('#check').disabled) return;
  $('#check').disabled=true;
  let online=false;
  try {
    const info=await request('/healthz',{},2500);
    online=info.status==='ok' || info.ok===true;
  } catch {}
  $('#status').textContent=online?'已连接本地 GMP-ISE MCP (18430)':'离线嵌入模式（已内置真实有限元云图与曲线）';
  $('#status').classList.toggle('online',online);
  $('#sync').hidden=!online;
  $('#check').disabled=false;
  if(!online) $('#feedback').textContent='';
}
$('#check').onclick=health;
setInterval(()=>{if(!document.hidden) health()},20000);
document.addEventListener('visibilitychange',()=>{if(!document.hidden) health()});
$('#sync').onclick=async () => {
  const source=specimen;
  $('#sync').disabled=true;
  $('#feedback').textContent='正在同步当前模型…';
  try {
    const rpc={jsonrpc:'2.0',id:Date.now(),method:'tools/call',params:{
      name:'control_gui_viewport',arguments:{view_preset:source===REAL_FEA.compression_2d?1:4,
        hud:'读本对照 · '+source.title}}};
    const response=await request('/mcp',{method:'POST',headers:{'Content-Type':'application/json'},
      body:JSON.stringify(rpc)},8000);
    const result=response.result;
    if(!result || result.isError || result.ok===false) throw Error();
    if(result.content?.[0]?.text && JSON.parse(result.content[0].text).ok===false) throw Error();
    if(source===specimen) $('#feedback').textContent='已同步当前模型视角与对照标题';
  } catch {
    if(source===specimen) $('#feedback').textContent='同步失败，请检查桌面桥接与访问授权';
  } finally {$('#sync').disabled=false}
};

const narrow=matchMedia('(max-width:1040px)');
function focusMode(on) {
  $('#shell').classList.toggle('focus',on);
  $('#sideBtn').setAttribute('aria-expanded',String(!on));
}
focusMode(narrow.matches);
narrow.onchange=()=>focusMode(narrow.matches);
$('#sideBtn').onclick=()=>focusMode(!$('#shell').classList.contains('focus'));
let onlyFav=false;
$('#onlyFav').onclick=()=>{
  onlyFav=!onlyFav;
  $('#onlyFav').setAttribute('aria-pressed',String(onlyFav));
  renderOutline();
};
function initialInteraction(){
  return {mx:-1,my:-1,rotYaw:0,rotPitch:0,lastClickX:-1,lastClickY:-1,action:null,actionId:0};
}
let inter=initialInteraction(), drag=null, pending=false;
function scheduleDraw(){
  if(pending) return;
  pending=true;
  requestAnimationFrame(()=>{pending=false;if(!playing) drawFrame()});
}
function locate(e) {
  const r=cv.getBoundingClientRect();
  inter.mx=(e.clientX-r.left)*960/r.width;
  inter.my=(e.clientY-r.top)*520/r.height;
}
cv.onpointerdown=e=>{
  if(!e.isPrimary || e.button!==0) return;
  locate(e); cv.setPointerCapture(e.pointerId);
  drag={id:e.pointerId,x:inter.mx,y:inter.my,yaw:inter.rotYaw,pitch:inter.rotPitch};
};
cv.onpointermove=e=>{
  if(!e.isPrimary) return;
  locate(e);
  if(drag){
    inter.rotYaw=drag.yaw+(inter.mx-drag.x)*.009;
    inter.rotPitch=Math.max(-1.5,Math.min(1.5,drag.pitch+(inter.my-drag.y)*.009));
  }
  scheduleDraw();
};
cv.onpointerup=e=>{
  if(!drag || drag.id!==e.pointerId) return;
  locate(e);
  if(Math.hypot(inter.mx-drag.x,inter.my-drag.y)<4){
    inter.lastClickX=inter.mx; inter.lastClickY=inter.my;
  }
  drag=null; drawFrame();
};
cv.onlostpointercapture=cv.onpointercancel=()=>{drag=null};
cv.onpointerleave=()=>{if(!drag){inter.mx=inter.my=-1;scheduleDraw()}};
$('#gates').onclick=e=>{
  if(!e.target.dataset.gate) return;
  inter.actionId++;
  inter.action=e.target.dataset.gate;
  drawFrame();
};
window.addEventListener('resize',()=>{scheduleDraw();drawChart()});
"""

HTML = f"""<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>FEM-AI · 智能有限元、PINN与混凝土机器学习可视化读本</title>
<style>
{inline_katex_css()}
*{{box-sizing:border-box}}
:root{{
  color-scheme:light;
  --paper:#faf9f4; --ink:#142b3a; --sub:#536777; --mint:#086963;
  --line:#d7dfdd; --tint:#e3efea;
  --ser:"Songti SC","STSong","Noto Serif CJK SC",Georgia,serif;
  --mono:"SFMono-Regular",Consolas,Menlo,monospace;
  --read:16px; --height:64px;
}}
body{{margin:0;background:var(--paper);color:var(--ink);font:var(--read)/1.65 -apple-system,"PingFang SC","Microsoft YaHei",system-ui,sans-serif}}
h1,h2,h3,p{{margin:0}}
button,select,input,textarea{{font:inherit;color:inherit}}
button{{background:none;cursor:pointer;border:0;padding:6px 10px;border-radius:6px}}
button:hover{{background:#137c7514;color:var(--mint)}}
button:disabled{{opacity:.38;cursor:default}}
kbd{{font:11px var(--mono);padding:2px 6px;border-radius:4px;border:1px solid var(--line);color:var(--sub);background:#fff}}
#bar{{border-bottom:1px solid var(--line);position:sticky;top:0;height:var(--height);padding:0 2vw;display:flex;align-items:center;gap:14px;background:var(--paper);z-index:20}}
.brand{{display:flex;align-items:center;gap:9px;font:700 22px Georgia;letter-spacing:.8px;color:var(--ink)}}
.brand-dot{{width:28px;height:28px;border-radius:7px;background:var(--mint);color:#fff;display:grid;place-items:center;font:700 14px var(--mono)}}
.bookName{{border-left:1px solid #cbd3d1;padding-left:14px;font:600 16px var(--ser);letter-spacing:.8px;color:var(--ink)}}
nav{{margin-left:auto;display:flex;align-items:center;gap:6px;font-size:13px}}
nav .pill{{border:1px solid var(--line);background:#fff;padding:5px 11px;border-radius:999px}}
#shell{{display:grid;grid-template-columns:284px minmax(0,1fr)}}
#side{{height:calc(100dvh - var(--height));position:sticky;top:var(--height);border-right:1px solid var(--line);background:#f3f4ee;display:flex;flex-direction:column;padding:14px 10px 10px;z-index:10}}
.switch{{display:grid;grid-template-columns:repeat(4,1fr);padding:3px;background:#e5e9e3;border-radius:8px;margin:0 4px 12px;gap:2px}}
.switch button{{font-size:12px;padding:5px 4px;white-space:nowrap}}
.switch button[aria-pressed=true]{{background:#fff;color:var(--mint);box-shadow:0 1px 4px #163b3320;font-weight:700}}
#outline{{overflow:auto;flex:1;scrollbar-width:thin}}
.groupHdr{{font:700 11px var(--mono);color:var(--mint);padding:10px 8px 4px;letter-spacing:.5px}}
#outline button.row{{font-size:13px;line-height:1.45;text-align:left;display:flex;width:100%;gap:8px;padding:7px 8px;color:#3d5361;border-radius:6px}}
#outline button.row small{{font:600 12px var(--mono);color:var(--mint);min-width:26px;padding-top:1px}}
#outline button.row.active{{background:#d5e9e1;color:#06544e;font-weight:650}}
#outline button.row.seen::after{{content:'✓';color:var(--mint);margin-left:auto;font-size:11px}}
#outline button.row.active::after{{content:''}}
.progress{{padding:10px 8px 4px;border-top:1px solid var(--line);font-size:12px;color:var(--sub)}}
.progress-top{{display:flex;justify-content:space-between}}
.track{{margin-top:6px;height:4px;background:#d4ddd6;border-radius:99px;overflow:hidden}}
.track>div{{background:var(--mint);height:100%;transition:width .25s}}
main{{min-width:0;width:100%;max-width:1460px;margin:0 auto;padding:18px clamp(18px,3vw,56px) 48px}}
.crumb{{display:flex;justify-content:space-between;align-items:center;color:var(--sub);font-size:13px;margin-bottom:6px}}
.crumb .route{{color:var(--mint);font:600 12.5px var(--mono)}}
h1{{font:700 clamp(24px,2.3vw,36px)/1.35 var(--ser);letter-spacing:.5px;color:var(--ink)}}
#lead{{color:var(--sub);font-size:var(--read);margin:6px 0 16px}}
.lab{{display:grid;grid-template-columns:minmax(0,1fr) 316px;border:1px solid #c9d6d5;border-radius:13px;overflow:hidden;background:#fff;box-shadow:0 8px 24px #142b3a0d}}
.visual{{min-width:0;background:#101f32;color:#fff;display:flex;flex-direction:column}}
.stage{{position:relative;flex:1;min-height:0;display:grid;grid-template-columns:minmax(0,1fr);place-items:center}}
.stage canvas{{display:block;width:100%;height:auto;min-width:0}}
.transport{{border-top:1px solid #ffffff1e;padding:9px 14px;display:flex;align-items:center;gap:8px;font:12px var(--mono);background:#0c1828}}
.transport button{{color:#dceaf6;padding:5px 8px;border-radius:6px}}
.transport button:hover{{background:#ffffff1c;color:#fff}}
#playBtn{{background:#6be0c0;color:#0f2436;font-weight:700;padding:5px 12px;border-radius:999px}}
#seek{{flex:1;accent-color:#6be0c0}}
.ctrl{{padding:16px 16px 14px;display:flex;flex-direction:column;gap:12px;background:#fcfcf9;border-left:1px solid var(--line)}}
.formulaBox{{grid-column:1/-1;min-width:0;overflow-x:auto;background:#fff8e9;color:#392f23;border-bottom:1px solid #e3d5bb;text-align:center}}
.formulaBox .katex-display{{width:max-content;min-width:100%;margin:0;padding:16px 20px}}
.sliders{{display:flex;flex-direction:column;gap:10px}}
.sRow label{{display:flex;justify-content:space-between;font-size:12.5px;color:#334a59;margin-bottom:3px}}
.sRow label b{{font:600 12px var(--mono);color:var(--mint)}}
.sRow input[type=range]{{width:100%;accent-color:var(--mint)}}
.kpis{{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:auto}}
.kpi{{background:#fff;border:1px solid var(--line);border-top:3px solid var(--mint);border-radius:7px;padding:7px 9px}}
.kpi .kl{{font-size:11px;color:var(--sub)}}
.kpi .kv{{font:700 13px var(--mono);color:var(--ink);margin-top:2px}}
.presetRow{{display:flex;gap:8px}}
.presetRow button{{flex:1;border:1px solid #b9d1cb;background:#f0f7f4;color:#075751;font-size:12.5px;font-weight:600;padding:7px 8px}}
.presetRow button:hover{{background:#086963;color:#fff}}
.cards{{display:grid;grid-template-columns:1.15fr .85fr;gap:18px;margin-top:20px}}
.card{{background:#fff;border:1px solid var(--line);border-radius:11px;padding:16px 18px}}
.card h2{{font:700 15px var(--ser);color:var(--ink);border-left:3.5px solid var(--mint);padding-left:9px;margin-bottom:10px}}
.guideText{{background:#f4f9f7;border:1px dashed #a7cfc3;border-radius:8px;padding:11px 13px;font-size:14px;color:#1b423e;margin-bottom:12px}}
.sylList{{margin:0;padding-left:18px;font-size:13.5px;color:#334a59;display:grid;gap:5px}}
.codeBox{{width:100%;min-height:132px;background:#0f1d2e;color:#d6e9fa;border:1px solid #263f5b;border-radius:8px;padding:10px 12px;font:12px/1.55 var(--mono);resize:vertical}}
.codeHdr{{display:flex;justify-content:space-between;align-items:center;margin-bottom:8px}}
.feaWrap{{margin-top:18px;background:#fff;border:1px solid #c3d9d3;border-radius:12px;padding:16px 18px;display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px;align-items:stretch}}
.feaWrap img{{width:100%;border-radius:8px;border:1px solid #1e354f;background:#0f172a;display:block}}
.feaKpis{{display:grid;grid-template-columns:repeat(auto-fit,minmax(135px,1fr));gap:8px;margin-top:10px}}
.feaBadge{{display:inline-block;background:#e3efea;color:var(--mint);font:700 11px var(--mono);padding:2px 8px;border-radius:999px;margin-bottom:6px}}
.bottomNav{{display:flex;justify-content:space-between;margin-top:22px;padding-top:14px;border-top:1px solid var(--line)}}
.bottomNav button{{border:1px solid var(--line);background:#fff;padding:8px 14px;font-size:13.5px;font-weight:600}}
.modalBg{{position:fixed;inset:0;background:rgba(16,31,50,.55);display:grid;place-items:center;z-index:50;padding:20px}}
.modal{{background:var(--paper);border:1px solid var(--line);border-radius:14px;width:min(960px,95vw);max-height:85vh;display:flex;flex-direction:column;overflow:hidden;box-shadow:0 20px 50px rgba(0,0,0,.3)}}
.modalTop{{padding:14px 18px;border-bottom:1px solid var(--line);display:flex;align-items:center;gap:10px;background:#fff}}
.modalTop input{{flex:1;padding:8px 12px;border:1px solid var(--line);border-radius:8px;font-size:14px}}
.modalBody{{padding:16px 18px;overflow:auto;display:grid;grid-template-columns:repeat(auto-fill,minmax(265px,1fr));gap:12px}}
.galItem{{background:#fff;border:1px solid var(--line);border-radius:9px;padding:12px;text-align:left;display:flex;flex-direction:column;gap:4px}}
.galItem:hover{{border-color:var(--mint);background:#f3faf7}}
.galItem small{{font:700 11px var(--mono);color:var(--mint)}}
.galItem b{{font:650 13.5px var(--ser);color:var(--ink)}}
.galItem span{{font-size:12px;color:var(--sub)}}
@media(max-width:1040px){{
  #shell{{grid-template-columns:1fr}}
  #side{{display:none}}
  .lab,.cards,.feaWrap{{grid-template-columns:minmax(0,1fr)}}
}}
[hidden]{{display:none!important}}
#shell.focus{{grid-template-columns:minmax(0,1fr)}}
.focus #side{{display:none}}
#onlyFav{{background:white;border:1px solid var(--line);font-size:13px;margin:0 4px 8px}}
#onlyFav[aria-pressed=true],#sync{{background:var(--mint);color:white}}
#readLine{{position:absolute;bottom:-1px;left:0;height:2px;background:var(--mint);transition:width .25s}}
.crumb,.transport,.linkRow,#gates{{display:flex;align-items:center;flex-wrap:wrap;gap:6px}}
#cv{{touch-action:pan-y}}
#cv.orbit{{touch-action:none;cursor:grab}}
#cv.orbit:active{{cursor:grabbing}}
#seek{{min-width:60px}}
#gates{{color:#9fdace;width:100%}}
#gates button{{border:1px solid #426076;min-width:34px}}
.card{{min-width:0}}
.codeBox{{min-height:232px;white-space:pre}}

.full{{grid-column:1/-1}}
.linkRow{{font-size:12px;gap:10px}}
#status{{background:#f2f4f5;border-radius:18px;padding:5px 10px}}
#status.online{{background:#def6ec;color:#146052}}
#zoom,#plot{{position:relative;background:#101f32;border-radius:10px;padding:0;overflow:hidden;color:white}}
#zoom{{cursor:zoom-in;display:grid;grid-template-columns:minmax(0,1fr);place-items:center}}
#zoom span{{position:absolute;bottom:8px;right:8px;background:#12253de6;font-size:12px;border-radius:5px;padding:4px 8px}}
#chart{{display:block;width:100%;height:260px;cursor:crosshair;touch-action:pan-y}}
#light{{background:#081321;color:white;border:0;width:100vw;height:100dvh;max-width:none;max-height:none;padding:0}}
#light img{{width:100%;height:100%;object-fit:contain;cursor:zoom-in}}
#light img.detail{{width:200%;height:180%;object-fit:contain;cursor:zoom-out}}
#closeLight{{position:fixed;right:18px;top:18px;background:white;color:#162635;z-index:1}}
#caseTitle{{font-size:13px;color:var(--mint);margin-top:6px}}
#feaNote{{margin:4px 0}}
@media(max-width:1040px){{
 #side{{display:flex;position:fixed;left:0;width:min(320px,90vw);box-shadow:6px 8px 18px #112d4030}}
 .bookName{{display:none}}

}}
@media(max-width:650px){{
 #bar{{gap:3px}} #galBtn,#printBtn,.brand-dot,#fontDown,#fontUp{{display:none}}
 .brand{{font-size:16px}} .crumb{{font-size:11px}}
 .lab,.cards,#shell{{grid-template-columns:minmax(0,1fr)}}
 .modalTop{{flex-wrap:wrap}}.modalTop input{{min-width:0}}
 .feaWrap{{padding:10px}}
}}
</style>
</head>
<body>
<header id="bar">
  <button id="sideBtn" title="切换目录" aria-label="切换目录" aria-controls="side">☰</button>
  <div id="readLine"></div>
  <div class="brand"><div class="brand-dot">FA</div>FEM-AI</div>
  <div class="bookName">智能有限元 · PINN神经算子 · 混凝土机器学习 可视化读本</div>
  <nav>
    <button id="galBtn" class="pill">实验目录 (20)</button>
    <button id="searchBtn" class="pill">搜索 <kbd>/</kbd></button>
    <button id="fontDown" title="减小字号">A-</button>
    <button id="fontUp" title="增大字号">A+</button>
    <button id="bmBtn" title="收藏本节">☆</button>
    <button id="printBtn" title="打印本节">打印</button>
  </nav>
</header>

<div id="shell">
  <aside id="side">
    <div class="switch" role="tablist">
      <button data-tf="0" aria-pressed="true">全部</button>
      <button data-tf="1" aria-pressed="false">专题一</button>
      <button data-tf="2" aria-pressed="false">专题二</button>
      <button data-tf="3" aria-pressed="false">专题三</button>
    </div>
    <button id="onlyFav" aria-pressed="false">仅看收藏</button>
    <div id="outline"></div>
    <div class="progress">
      <div class="progress-top"><span id="progLbl">已读 1 / 20 节</span><span id="progPct">5%</span></div>
      <div class="track"><div id="progBar" style="width:5%"></div></div>
    </div>
  </aside>

  <main>
    <div class="crumb">
      <span class="route" id="routeLbl"></span>
      <div><kbd>←</kbd> <kbd>→</kbd> 翻节 · <kbd>Space</kbd> 暂停 · <kbd>/</kbd> 搜索</div>
    </div>
    <h1 id="chTitle"></h1>
    <p id="lead"></p>

    <section class="lab">
      <div class="formulaBox" id="formulaBox" role="region" aria-label="本节公式" tabindex="0"></div>
      <div class="visual">
        <div class="stage"><canvas id="cv" width="960" height="520"></canvas></div>
        <div class="transport">
          <div id="gates" hidden>拖动旋转 · 量子门 <button data-gate="H">H</button><button data-gate="X">X</button><button data-gate="Y">Y</button><button data-gate="Z">Z</button><button data-gate="reset">重置 |0⟩</button></div>
          <button id="playBtn">⏸ 暂停</button>
          <button id="resetBtn">↺ 复位</button>
          <input id="seek" aria-label="仿真进度" type="range" min="0" max="1" step="0.002" value="0.25">
          <button id="pngBtn">导出帧 PNG</button>
        </div>
      </div>
      <div class="ctrl">
        <div class="sliders" id="sliderBox"></div>
        <div class="presetRow">
          <button id="presetBtn">⇄ 切换对照组</button>
          <button id="defBtn">恢复默认</button>
        </div>
        <div class="kpis" id="kpiBox"></div>
      </div>
    </section>

    <section class="cards">
      <div class="card">
        <h2>观察与思考</h2>
        <div class="guideText" id="guideBox"></div>
        <ul class="sylList" id="sylBox"></ul>
      </div>
      <div class="card">
        <div class="codeHdr">
          <h2 style="margin:0">Clojure 算法实现代码</h2>
          <button id="copyBtn" style="border:1px solid var(--line);font-size:12px">复制代码</button>
        </div>
        <textarea class="codeBox" id="codeBox" spellcheck="false"></textarea>
      </div>
    </section>

    <section class="feaWrap" id="feaPanel">
      <div class="full">
        <span class="feaBadge">GMP-ISE · 有限元验证</span>
        <h2 id="feaTitle"></h2>
        <p id="feaNote" style="font-size:13.5px;color:#395161"></p>
        <div class="feaKpis" id="feaKpis"></div>
        <div id="caseTitle"></div>
      </div>
      <button id="zoom"><img id="feaImg" alt=""><span>⤢ 放大 VTK 云图</span></button>
      <div id="plot"><canvas id="chart" aria-label="求解器位移与载荷采样曲线"></canvas></div>
      <div class="linkRow full">
        <button id="csvBtn" style="border:1px solid var(--line)">导出曲线 CSV</button>
        <b>GMP-ISE 桌面端实时联动</b>
        <span role="status" id="status">检测中…</span>
        <button id="check" class="pill">重新检测</button>
        <button hidden id="sync" title="将桌面当前模型切换至标准视角并显示本节算例名称">同步桌面端三维视图</button>
        <span id="feedback" role="status"></span>
      </div>
    </section>
    <dialog id="light" aria-label="VTK 云图全屏查看">
      <button id="closeLight">关闭 ×</button><img id="large" alt="">
    </dialog>


    <div class="bottomNav">
      <button id="prevBtn">← 上一节</button>
      <button id="nextBtn">下一节 →</button>
    </div>
  </main>
</div>

<div class="modalBg" id="modalBg" hidden>
  <div class="modal">
    <div class="modalTop">
      <strong style="font:700 15px var(--ser)">实验目录与全文搜索</strong>
      <input id="searchIn" type="search" placeholder="输入关键词：PINN / GNN / DeepONet / SHAP / Optuna / 起重机 / 混凝土 / 量子...">
      <button id="modalClose">关闭 ✕</button>
    </div>
    <div class="modalBody" id="modalBody"></div>
  </div>
</div>

<script>
const CHAPTERS = {compact(CHAPTERS)};
window.REAL_FEA = {compact(EMBED_FEA)};
</script>
<script>
{K1}
</script>
<script>
{K2}
</script>
<script>
{K3}
</script>
<script>
const $ = s => document.querySelector(s);
const TOPIC_NAMES = {{
  1: '专题一 · 人工智能有限元仿真（4 天）',
  2: '专题二 · 大模型 PINN + 神经算子 + Codex（5 天）',
  3: '专题三 · 机器学习混凝土性能预测（4 天）'
}};

let curIdx = 0, topicFilter = 0, playing = true, simT = 0.25, usingPreset = false;
let curParams = [];
function readSet(key) {{
  try {{return new Set(JSON.parse(localStorage.getItem(key) || '[]'))}}
  catch {{return new Set()}}
}}
function saveSet(key, values) {{
  try {{localStorage.setItem(key, JSON.stringify([...values]))}} catch {{}}
}}
let seen = readSet('femai_seen');
let bookmarks = readSet('femai_bm');

const cv = $('#cv'), ctx = cv.getContext('2d');

{INTERACTIVE}
function renderOutline() {{
  const box = $('#outline');
  box.innerHTML = '';
  let lastT = 0;
  CHAPTERS.forEach((ch, idx) => {{
    if (onlyFav && !bookmarks.has(ch.id)) return;
    if (topicFilter && ch.topic !== topicFilter) return;
    if (ch.topic !== lastT) {{
      const h = document.createElement('div');
      h.className = 'groupHdr';
      h.textContent = TOPIC_NAMES[ch.topic];
      box.appendChild(h);
      lastT = ch.topic;
    }}
    const b = document.createElement('button');
    b.className = 'row' + (idx === curIdx ? ' active' : '') + (seen.has(ch.id) ? ' seen' : '');
    b.innerHTML = `<small>${{ch.id}}</small><span>${{ch.title}}</span>`;
    b.onclick = () => selectChapter(idx);
    box.appendChild(b);
  }});
  if (!box.childElementCount) box.textContent='暂无收藏，点击顶部 ☆ 收藏本节';
  const pct = Math.round((seen.size / CHAPTERS.length) * 100);
  $('#progLbl').textContent = `已读 ${{seen.size}} / ${{CHAPTERS.length}} 节`;
  $('#progPct').textContent = pct + '%';
  $('#readLine').style.width = $('#progBar').style.width = pct + '%';
}}

function buildSliders(ch) {{
  const sb = $('#sliderBox');
  sb.innerHTML = '';
  curParams = ch.sliders.map(s => s[4]);
  usingPreset = false;
  $('#presetBtn').textContent = '⇄ 切换对照组';
  ch.sliders.forEach((s, i) => {{
    const row = document.createElement('div');
    row.className = 'sRow';
    row.innerHTML = `<label><span>${{s[0]}}</span><b id="sv_${{i}}">${{s[4]}}</b></label>`
      + `<input type="range" aria-label="${{s[0]}}" id="sr_${{i}}" min="${{s[1]}}" max="${{s[2]}}" step="${{s[3]}}" value="${{s[4]}}">`;
    sb.appendChild(row);
    const inp = row.querySelector('input');
    inp.oninput = () => {{
      curParams[i] = parseFloat(inp.value);
      $(`#sv_${{i}}`).textContent = curParams[i];
      drawFrame();
    }};
  }});
}}

function selectChapter(idx) {{
  curIdx = Math.max(0, Math.min(CHAPTERS.length - 1, idx));
  const ch = CHAPTERS[curIdx];
  drag=null; inter=initialInteraction();
  const quantum=ch.kernel==='codex_quantum_bloch';
  if(quantum) window.KERNELS[ch.kernel]._state=null;
  $('#gates').hidden=!quantum;
  cv.classList.toggle('orbit',quantum);
  if(narrow.matches) focusMode(true);
  window.scrollTo(0,0);
  seen.add(ch.id);
  saveSet('femai_seen', seen);
  location.hash = ch.id;

  $('#routeLbl').textContent = `${{ch.day}} · 第 ${{ch.id}} 节`;
  $('#chTitle').textContent = `${{ch.id}}  ${{ch.title}}`;
  $('#lead').textContent = ch.lead;
  const formula = $('#formulaBox');
  formula.innerHTML = ch.formula_html;
  formula.scrollLeft = 0;
  $('#guideBox').textContent = '观察引导：' + ch.guide;
  $('#sylBox').innerHTML = ch.syllabus.map(x => `<li>${{x}}</li>`).join('');
  $('#codeBox').value = ch.code;
  $('#bmBtn').textContent = bookmarks.has(ch.id) ? '★' : '☆';
  $('#prevBtn').disabled = (curIdx === 0);
  $('#nextBtn').disabled = (curIdx === CHAPTERS.length - 1);

  const fea = REAL_FEA[ch.fea_key];
  if (fea) {{
    $('#feaPanel').hidden = false;
    specimen = REAL_FEA[fea.source || ch.fea_key];
    $('#feaImg').src = specimen.img;
    $('#feaImg').alt = specimen.title;
    $('#caseTitle').textContent = (fea.source?'独立对照 · '+specimen.title:'VTK 云图与求解器响应') +
      ' · 汇总峰值 '+specimen.peak_force_kn+' kN';
    $('#feedback').textContent='';
    cursor=null; drawChart();
    $('#feaTitle').textContent = fea.title;
    $('#feaNote').textContent = ch.fea_note;
    $('#feaKpis').innerHTML = fea.kpis.map(([k, v]) =>
      `<div class="kpi"><div class="kl">${{k}}</div><div class="kv">${{v}}</div></div>`
    ).join('');
  }} else {{
    $('#feaPanel').hidden = true;
  }}

  playing = !!ch.animated;
  $('#playBtn').textContent = playing ? '⏸ 暂停' : '▶ 播放';
  simT = ch.animated ? 0.18 : 0.5;
  $('#seek').value = simT;
  buildSliders(ch);
  renderOutline();
  drawFrame();
}}

function drawFrame() {{
  const ch = CHAPTERS[curIdx];
  const kern = window.KERNELS[ch.kernel];
  if (!kern) throw Error('无法加载实验 '+ch.id);
  fitCanvas(cv,960,520);
  ctx.save();
  let kpis;
  try {{
    kpis = kern.draw(ctx, 960, 520, curParams, simT, inter) || [];
  }} finally {{
    inter.action=null;
    ctx.restore();
  }}
  const markup = kpis.map(o =>
    `<div class="kpi"><div class="kl">${{o.k}}</div><div class="kv">${{o.v}}</div></div>`
  ).join('');
  if (markup !== previousKpis) {{ $('#kpiBox').innerHTML = previousKpis = markup; }}
}}

let previousKpis='', lastTs = 0;
function loop(ts) {{
  if (lastTs && playing && !light.open) {{
    const dt = Math.min(0.05, (ts - lastTs) / 1000);
    simT = (simT + dt * 0.14) % 1;
    $('#seek').value = simT;
    drawFrame();
  }}
  lastTs = ts;
  requestAnimationFrame(loop);
}}

$('#playBtn').onclick = () => {{
  playing = !playing;
  $('#playBtn').textContent = playing ? '⏸ 暂停' : '▶ 播放';
}};
$('#resetBtn').onclick = () => {{
  inter=initialInteraction(); drag=null;
  simT = 0.05; $('#seek').value = simT;
  const ch = CHAPTERS[curIdx];
  if (window.KERNELS[ch.kernel]._state) window.KERNELS[ch.kernel]._state = null;
  drawFrame();
}};
$('#seek').oninput = e => {{ simT = parseFloat(e.target.value); drawFrame(); }};
$('#presetBtn').onclick = () => {{
  const ch = CHAPTERS[curIdx];
  if(ch.kernel==='codex_quantum_bloch') window.KERNELS[ch.kernel]._state=null;
  usingPreset = !usingPreset;
  $('#presetBtn').textContent = usingPreset ? '✓ 对照组已启用' : '⇄ 切换对照组';
  ch.sliders.forEach((s, i) => {{
    const v = usingPreset ? s[5] : s[4];
    curParams[i] = v;
    $(`#sr_${{i}}`).value = v;
    $(`#sv_${{i}}`).textContent = v;
  }});
  drawFrame();
}};
$('#defBtn').onclick = () => {{
  usingPreset = true;
  $('#presetBtn').click();
}};
$('#pngBtn').onclick = () => {{
  const a = document.createElement('a');
  a.download = `fem_ai_ch_${{CHAPTERS[curIdx].id}}.png`;
  a.href = cv.toDataURL('image/png');
  a.click();
}};
$('#copyBtn').onclick = async () => {{
  try {{
    await navigator.clipboard.writeText($('#codeBox').value);
    $('#copyBtn').textContent='已复制 ✓';
  }} catch {{
    $('#codeBox').select();
    $('#copyBtn').textContent='已选中，请复制';
  }}
  setTimeout(() => $('#copyBtn').textContent = '复制代码', 1200);
}};
$('#prevBtn').onclick = () => selectChapter(curIdx - 1);
$('#nextBtn').onclick = () => selectChapter(curIdx + 1);
$('#bmBtn').onclick = () => {{
  const id = CHAPTERS[curIdx].id;
  if (bookmarks.has(id)) bookmarks.delete(id); else bookmarks.add(id);
  renderOutline();
  saveSet('femai_bm', bookmarks);
  $('#bmBtn').textContent = bookmarks.has(id) ? '★' : '☆';
}};
$('#printBtn').onclick = () => window.print();
let fontPx = 16;
$('#fontDown').onclick = () => {{ fontPx = Math.max(13, fontPx - 1); document.documentElement.style.setProperty('--read', fontPx + 'px'); }};
$('#fontUp').onclick = () => {{ fontPx = Math.min(20, fontPx + 1); document.documentElement.style.setProperty('--read', fontPx + 'px'); }};

document.querySelectorAll('.switch button').forEach(b => {{
  b.onclick = () => {{
    topicFilter = parseInt(b.dataset.tf, 10);
    document.querySelectorAll('.switch button').forEach(x => x.setAttribute('aria-pressed', x === b ? 'true' : 'false'));
    renderOutline();
  }};
}});

function openModal(focusSearch) {{
  $('#modalBg').hidden = false;
  renderModal($('#searchIn').value);
  if (focusSearch) $('#searchIn').focus();
}}
function renderModal(q) {{
  const kw = (q || '').trim().toLowerCase();
  const body = $('#modalBody');
  body.innerHTML = '';
  CHAPTERS.forEach((ch, idx) => {{
    const hay = `${{ch.id}} ${{ch.title}} ${{ch.lead}} ${{ch.day}} ${{ch.syllabus.join(' ')}} ${{ch.formula}}`.toLowerCase();
    if (kw && !hay.includes(kw)) return;
    const item = document.createElement('button');
    item.className = 'galItem';
    item.innerHTML = `<small>${{ch.day}} · ${{ch.id}}</small><b>${{ch.title}}</b><span>${{ch.lead}}</span>`;
    item.onclick = () => {{ $('#modalBg').hidden = true; selectChapter(idx); }};
    body.appendChild(item);
  }});
}}
$('#galBtn').onclick = () => openModal(false);
$('#searchBtn').onclick = () => openModal(true);
$('#modalClose').onclick = () => $('#modalBg').hidden = true;
$('#modalBg').onclick = e => {{ if (e.target === $('#modalBg')) $('#modalBg').hidden = true; }};
$('#searchIn').oninput = e => renderModal(e.target.value);

window.addEventListener('keydown', e => {{
  if(light.open) return;
  if(e.target.id === 'formulaBox' && ['ArrowLeft', 'ArrowRight'].includes(e.key)
      && e.target.scrollWidth > e.target.clientWidth) return;
  if(!$('#modalBg').hidden) {{
    if(e.key==='Escape') $('#modalBg').hidden=true;
    return;
  }}
  if(e.key===' ' && e.target.tagName==='BUTTON' && e.target.matches('#gates button,#zoom,#sideBtn,#onlyFav')) return;
  if (['INPUT', 'TEXTAREA'].includes(document.activeElement.tagName)) {{
    if (e.key === 'Escape') $('#modalBg').hidden = true;
    return;
  }}
  if (e.key === '/') {{ e.preventDefault(); openModal(true); }}
  else if (e.key === 'Escape') $('#modalBg').hidden = true;
  else if (e.key === 'ArrowRight') selectChapter(curIdx + 1);
  else if (e.key === 'ArrowLeft') selectChapter(curIdx - 1);
  else if (e.key === ' ') {{ e.preventDefault(); $('#playBtn').click(); }}
}});

health();
const initHash = location.hash.replace('#', '');
const initIdx = CHAPTERS.findIndex(c => c.id === initHash);
selectChapter(initIdx >= 0 ? initIdx : 0);
requestAnimationFrame(loop);
</script>
</body>
</html>
"""

# Includes the embedded WOFF2 fonts and all 20 pre-rendered equations.
if len(HTML.encode("utf-8")) >= 1_400_000:
    raise ValueError("Single-file edition exceeds the size budget")
with open(OUT_HTML, "w", encoding="utf-8") as f:
    f.write(HTML)
print(f"BUILT SINGLE-FILE INTERACTIVE VISUAL BOOK -> index.html ({os.path.getsize(OUT_HTML)/1024:.1f} KB)")
