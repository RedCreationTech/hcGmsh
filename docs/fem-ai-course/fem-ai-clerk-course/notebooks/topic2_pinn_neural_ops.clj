^{:nextjournal.clerk/visibility {:code :hide}}
(ns topic2-pinn-neural-ops
  (:require [nextjournal.clerk :as clerk]
            [fem-ai.algo.topic2 :as algo2]
            [fem-ai.gmp-mcp :as gmp]
            [fem-ai.viewers :as v]))

{:nextjournal.clerk/visibility {:code :hide}}

(v/course-nav :topic2)
(v/load-kernel-runtime! [2])
(v/hero-banner
 {:badge "专题二 · Day 1–5"
  :title "物理信息神经网络与神经算子"
  :subtitle "从 PDE 弱形式和能量原理出发，追踪边界条件、时间因果与算子泛化。用解析解、可执行 Clojure 和 GMP-ISE 自主有限元平台数据复核关键结果。"
  :stats [{:label "交互实验" :value "7"}
          {:label "Clojure 数值演算" :value "7"}
          {:label "随堂自测" :value "4"}]})

;; ## Day 1–2 · PDE 分类与离散
;;
;; ### 2.1 PDE 数学结构与 FDM / FEM 弱形式 / PINN 统一对照
;;
;; 对稳态热传导，$u$ 为温度、$k>0$ 为导热系数。给定温度的边界记为 $\Gamma_D$，给定通量项的边界记为 $\Gamma_N$。
;; 令检验函数 $v$ 在 $\Gamma_D$ 为零，乘以 $v$ 后分部积分，边界项即为自然边界条件的贡献。
;;
;; $$
;; \begin{aligned}
;; -\nabla\cdot(k\nabla u)&=f,\qquad u|_{\Gamma_D}=\bar u,\quad (k\nabla u\cdot n)|_{\Gamma_N}=\bar t,\\
;; a(u,v)&=\int_\Omega k\nabla u\cdot\nabla v\,d\Omega,\\
;; \ell(v)&=\int_\Omega fv\,d\Omega+\int_{\Gamma_N}\bar t\,v\,d\Gamma,\\
;; a(u,v)&=\ell(v),\qquad \Pi[u]=\tfrac12 a(u,u)-\ell(u).
;; \end{aligned}
;; $$
;;
;; 流量向外的物理热通量为 $-k\nabla u\cdot n$，此处 $\bar t$ 采用弱式右端的符号。线弹性类比为
;; $-\nabla\cdot\sigma=b$，自然边界为 $\sigma n=\bar t$。超弹性由应变能求应力，塑性还需更新内部变量。
;; 热方程 $u_t=\kappa\Delta u$ 描述平滑扩散，波方程 $u_{tt}=c^2\Delta u$ 描述有限速度传播。
;;
;; | 方法 | 未知量 | 离散与约束 |
;; | --- | --- | --- |
;; | FDM | 网格节点值 | 用中心差分逼近点上的导数，另行处理边界模板 |
;; | FEM | 基函数系数 | 用单元积分构造弱式，消元施加本质边界条件 |
;; | PINN | 网络参数 | 自动微分求导，以配置点残差和边界损失训练，亦可显式构造满足边界的输出 |
;;
;; 对二阶强残差，激活函数需提供有意义的二阶导数。可用 $\tanh$ 或 $\sin$，用 Adam 找到可用解，再以 L-BFGS 精化，并分别监控残差和边界误差。

(v/interactive-lab
 {:id "2.1"
  :day "专题二 · Day 1–2"
  :title "PDE 数学结构与 FDM / FEM 弱形式 / PINN 统一对照"
  :kernel "pde_fdm_fem_pinn"
  :topic 2
  :animated? true
  :lead "稳态平衡、扩散和波传播分别体现椭圆、抛物和双曲方程的特征。对泊松方程分部积分，把一个导数转移给检验函数，就能使用分段线性的有限元基函数。"
  :formula "\\begin{aligned}-\\nabla\\cdot(k\\nabla u)&=f,\\quad x\\in\\Omega,\\\\[3pt] u|_{\\Gamma_D}&=\\bar u,\\quad (k\\nabla u\\cdot n)|_{\\Gamma_N}=\\bar t,\\\\[3pt] \\int_\\Omega k\\nabla u\\cdot\\nabla v\\,d\\Omega&=\\int_\\Omega fv\\,d\\Omega+\\int_{\\Gamma_N}\\bar t\\,v\\,d\\Gamma,\\quad v|_{\\Gamma_D}=0.\\end{aligned}"
  :guide "切换三类方程，比较幅值随时间的变化。对光滑的泊松解，网格步长减半后，线性插值的 L² 误差约缩小几倍？"
  :syllabus ["固体平衡/线弹性/超弹性/塑性、不可压缩 Navier-Stokes 与稳瞬态热传导 PDE 推导"
              "偏微分方程三大分类（椭圆/抛物/双曲）与强形式、弱形式、变分形式等价转换"
              "FDM、FEM 与 PINN 在离散机制、物理约束、数据需求与求解目标四维对比"
              "深度网络、激活函数（tanh/sin）、自动微分、正则化与优化器（Adam+L-BFGS）"]
  :sliders [["FEM 单元剖分数 N_e" 3 16 1 6 14]
             ["PDE 类型 (0=椭圆 1=抛物 2=双曲)" 0 2 1 0 2]
             ["PINN 隐藏层深度" 1 6 1 4 2]]
  :code ";; Clojure · 2.1 一维泊松方程的 P1 FEM 与配置点残差 · fem-ai.algo.topic2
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
     :collocation-mse (/ (reduce + (map #(* % %) residuals)) (count residuals))}))"})

;; #### 数值演算 · 帽函数装配与 Thomas 消元
;;
;; 取 $u(0)=u(1)=0$、$f(x)=\pi^2\sin(\pi x)$，精确解是 $\sin(\pi x)$。单元长度为 $h$，
;; 两个局部帽函数在参考坐标 $s\in[0,1]$ 为 $1-s,s$。单元刚度为
;; $h^{-1}\left[\begin{smallmatrix}1&-1\\-1&1\end{smallmatrix}\right]$。
;; 用两点 Gauss 积分装配荷载向量，固定两端后，内部刚度的主对角为 $2/h$、邻对角为 $-1/h$。
;; Thomas 算法只保留消元后的上对角和右端，时间与空间成本均随单元数线性增长。
;; 图上折线是实际分段线性解，表中 $L^2$ 误差用 4096 个中点估计。把 4 个单元加密至 16 个，检验误差是否约缩小 16 倍。

^{::clerk/visibility {:code :show :result :show}}
(letfn [(exact [x] (Math/sin (* Math/PI x)))
        (load-at [x] (* Math/PI Math/PI (exact x)))
        (interpolate [nodes x]
          (let [n (dec (count nodes))
                e (min (dec n) (int (* n x)))
                s (- (* n x) e)]
            (+ (* (- 1.0 s) (nodes e)) (* s (nodes (inc e))))))
        (l2-error [nodes]
          (let [samples 4096]
            (Math/sqrt (/ (reduce + (for [j (range samples)
                                          :let [x (/ (+ j 0.5) samples)
                                                error (- (interpolate nodes x) (exact x))]]
                                      (* error error)))
                          samples))))]
  (let [meshes [4 16]
        solutions (mapv #(algo2/solve-poisson-fem-1d % load-at) meshes)
        errors (mapv l2-error solutions)
        data (into (mapv (fn [j]
                          (let [x (/ j 128.0)]
                            {:x x :u (exact x) :series "精确解"}))
                        (range 129))
                   (for [[n nodes] (map vector meshes solutions)
                         [j u] (map-indexed vector nodes)]
                     {:x (/ (double j) n) :u u :series (str "FEM N=" n)}))]
    (clerk/col
     (v/vl-chart
      {:title "一维泊松方程 · 线性 FEM 与精确解"
       :height 260
       :data {:values data}
       :mark {:type "line" :strokeWidth 2.4}
       :encoding {:x {:field "x" :type "quantitative" :title "位置 x"}
                  :y {:field "u" :type "quantitative" :title "解 u(x)"}
                  :color {:field "series" :type "nominal" :title nil}
                  :strokeDash {:field "series" :type "nominal" :legend nil}
                  :tooltip [{:field "series" :type "nominal" :title "解"}
                            {:field "x" :type "quantitative" :format ".3f"}
                            {:field "u" :type "quantitative" :format ".5f"}]}})
     (clerk/table
      {"单元数 N" meshes
       "L² 误差" (mapv #(format "%.6e" %) errors)
       "由 N=4 加密后的误差缩小倍率" ["—" (format "%.2f" (apply / errors))]}))))

(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :tensile_q235_3d)]
  (v/fea-verification-card
   {:fea-key :tensile_q235_3d
    :title "Q235 钢结构 3D 标准拉伸试样（GB/T 228.1）"
    :note "对照拉伸反力与位移。弱形式中的边界力对虚位移做功，反力也可用于检验整体平衡。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

(v/quiz-card
 {:id "t2-pde-taxonomy"
  :title "随堂自测 · PDE 分类"
  :question "两端温度恒定。一段内部温度扰动随时间逐渐衰减，应选择哪一类 PDE，给定什么数据？"
  :options ["椭圆型泊松方程，给出初始温度即可"
            "抛物型热方程，给出初始温度与两端温度"
            "双曲型波方程，只给初始温度"
            "抛物型热方程，给出初始温度与初始升温速度"]
  :answer-idx 1
  :explanation "热方程在时间上是一阶，需要一个初始温度场。端点温度提供空间边界条件。波动方程在时间上为二阶，还需要初始速度。"})

;; ## Day 3 · 强残差与能量方法
;;
;; ### 2.2 Burgers 方程 · 正问题、陡层与黏度反演
;;
;; 连续时间 PINN 用同一个网络 $u_\theta(x,t)$ 表示时空场。经典黏性基准取 $x\in[-1,1]$，
;; $u(x,0)=-\sin(\pi x)$，$u(\pm1,t)=0$。正问题固定 $\nu$。逆问题同时更新网络与黏度，
;; 例如用 $\nu=\operatorname{softplus}(\eta)$ 保证黏度为正。
;;
;; $$
;; \begin{aligned}
;; r_\theta &= \partial_t u_\theta + u_\theta\partial_x u_\theta-\nu\,\partial_{xx}u_\theta,\\
;; \mathcal L &=\lambda_r\langle r_\theta^2\rangle_f
;; +\lambda_0\bigl\langle\bigl(u_\theta(x,0)+\sin(\pi x)\bigr)^2\bigr\rangle_0\\
;; &\quad+\lambda_b\langle u_\theta^2\rangle_b
;; +\lambda_d\bigl\langle(u_\theta-u_{\mathrm{obs}})^2\bigr\rangle_d.
;; \end{aligned}
;; $$
;;
;; 无黏特征线的速度为 $u$，初值斜率最负的位置先出现特征线汇聚。正黏度将间断极限展宽成陡层。
;; 先固定配置点比较不同 $\nu$，再固定 $\nu$ 改变点数。独立加密中心区的验证网格，同时报告残差和 $\max_x|u_x|$，
;; 以识别全域均方损失掩盖的局部误差。反演时对含陡层和远离陡层的观测做独立检验。

(v/interactive-lab
 {:id "2.2"
  :day "专题二 · Day 3 上午"
  :title "经典 PINN 奠基案例：Burgers 方程非线性激波与参数反演"
  :kernel "burgers_pinn"
  :topic 2
  :animated? true
  :lead "黏性 Burgers 方程中，对流使波前变陡，扩散抑制梯度增长。正问题给定黏度求速度，反问题则利用速度观测与方程残差共同估计黏度。"
  :formula "\\begin{aligned}\\partial_t u+u\\,\\partial_x u&=\\nu\\,\\partial_{xx}u, && -1<x<1,\\quad t>0,\\\\[3pt] u(x,0)&=-\\sin(\\pi x), && u(\\pm 1,t)=0.\\end{aligned}"
  :guide "降低 ν 后再减少配置点，中心陡层的斜率有何变化？正黏度下的光滑陡层和无黏极限的间断有何区别？"
  :syllabus ["Raissi et al. (2019) PINN 开山论文精读：正问题、逆问题与连续/离散时间模型"
              "连续时间 PINN 的建模流程：时空域、Dirichlet 边界、初始条件与 PDE 残差"
              "Burgers 方程强非线性激波捕捉：网络架构（FNN/MFNN）、Glorot 初始化与损失配权"
              "反问题可微学习：从稀疏含噪观测联合辨识隐藏 PDE 粘性系数 ν"]
  :sliders [["运动粘性系数 ν" 0.005 0.080 0.001 0.012 0.005]
             ["PINN 配置点数 N_f" 20 400 5 180 35]
             ["观测数据噪声水平" 0.0 0.12 0.01 0.02 0.09]]
  :code ";; Clojure · 2.2 Burgers 强残差与黏度反演 · fem-ai.algo.topic2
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
     :forward-loss (loss true-nu samples)}))"})

;; #### 数值演算 · 从相邻速度场反演黏度
;;
;; 在 $[-1,1]$ 上用迎风差分生成无噪声快照，再用相同的离散格式反演 $\nu$。
;; 比较给定值与反演值可以检验正反算的一致性。换用含噪观测时，误差还会受到空间差分的影响。

^{::clerk/visibility {:code :show :result :show}}
(let [n 80
      dx (/ 2.0 n)
      dt 0.001
      initial (mapv (fn [i]
                      (if (or (zero? i) (= i n))
                        0.0
                        (- (Math/sin (* Math/PI (dec (* i dx)))))))
                    (range (inc n)))
      viscosities [0.005 0.012 0.05]
      estimates (mapv (fn [nu]
                        (let [step #(algo2/burgers-fd-step % nu dx dt)
                              snapshots (take 21 (iterate step initial))]
                          (algo2/burgers-inverse-viscosity snapshots dx dt)))
                      viscosities)]
  (clerk/table
   {"给定黏度" viscosities
    "反演黏度" (mapv #(format "%.6f" %) estimates)
    "绝对误差" (mapv #(format "%.2e" (abs (- %1 %2))) estimates viscosities)}))

;; #### 独立工程对照 · HSRC 离线迭代混合试验 + MAC 前馈逆补偿实算

(let [result (:hsrc (gmp/load-bundle))]
  (clerk/table
   {"GMP-ISE 分析输出" ["首轮界面 RMS（%）", "收敛后 RMS（%）", "迭代轮次"]
    "结果"
    [(:initial_rms_error_pct result) (:final_rms_error_pct result) (:iterations_run result)]}))

(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :tensile_q235_3d)]
  (v/fea-verification-card
   {:fea-key :tensile_q235_3d
    :title "Q235 钢结构 3D 标准拉伸试样（GB/T 228.1）"
    :note "HSRC 的界面误差历史展示了迭代收敛。它和 Burgers 方程的配置点残差定义不同，数值不能直接比较。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ### 2.3 DEM 与 mDEM · 势能、应力集中和局部验证
;;
;; 在线弹性、小变形和保守载荷下，令 $\varepsilon(u)=\tfrac12(\nabla u+\nabla u^\top)$、
;; $\sigma=C:\varepsilon$。满足本质位移约束的试探场使势能驻定，在线弹性稳定条件下取最小值。
;;
;; $$
;; \begin{aligned}
;; \ell(v)&=\int_\Omega b\cdot v\,d\Omega+\int_{\Gamma_t}\bar t\cdot v\,d\Gamma,\\
;; \Pi[u_\theta]&=\tfrac12\int_\Omega\varepsilon(u_\theta):C:\varepsilon(u_\theta)\,d\Omega-\ell(u_\theta),\\
;; \delta\Pi[u_\theta;v]&=\int_\Omega\sigma(u_\theta):\varepsilon(v)\,d\Omega-\ell(v)=0.
;; \end{aligned}
;; $$
;;
;; 位移 DEM 由位移的一阶导数得到应变和应力。典型 mDEM 可另设 $\sigma_\theta$ 输出，
;; 加入 $\|\sigma_\theta-C:\varepsilon(u_\theta)\|^2$ 本构一致性项，并约束指定边界上的牵引力。
;; Delaunay 三角剖分给离散积分点分配面积权重。孔边加密后，应分别检查总势能和孔边峰值的变化。

(v/interactive-lab
 {:id "2.3"
  :day "专题二 · Day 3 & Day 5"
  :title "深度能量法（DEM）与混合深能法（mDEM）应力集中突破"
  :kernel "dem_mdem_stress"
  :topic 2
  :animated? false
  :lead "深能量法用位移的一阶导数构造势能，混合方法另设应力输出并约束本构一致性。孔边的应力峰值对积分点分布很敏感，整体能量收敛未必意味着峰值准确。"
  :formula "\\begin{aligned}\\Pi[u_\\theta]&=\\int_\\Omega\\Psi\\bigl(\\varepsilon(u_\\theta)\\bigr)\\,d\\Omega-\\ell(u_\\theta),\\\\[3pt] \\theta^\\star_{\\mathrm{DEM}}&\\in\\arg\\min_\\theta\\Pi[u_\\theta],\\\\[3pt] \\mathcal L_{\\mathrm{mDEM}}&=\\Pi[u_\\theta]+\\lambda\\int_\\Omega\\bigl\\lVert\\sigma_\\theta-C:\\varepsilon(u_\\theta)\\bigr\\rVert^2\\,d\\Omega.\\end{aligned}"
  :guide "切换三种方法比较孔边峰值。无限大板单轴拉伸圆孔的理论集中系数为 3，有限宽板和双缺口板还能直接套用吗？"
  :syllabus ["深度能量法（DEM/DRM）：最小势能原理与深度学习损失函数的数学同构性"
              "线弹性势能的一阶导数与自然边界条件的弱施加"
              "Computers & Geotechnics 弹塑性地基 Footing 正/逆问题：自适应采样与指数加速"
              "JCP 混合深能法（mDEM）：增广应力网络输出 + Delaunay 积分估计孔口/缺口应力集中"]
  :sliders [["圆孔半径比 a/W" 0.12 0.38 0.01 0.22 0.34]
             ["求解范式 (0=mDEM 1=DEM 2=经典PINN)" 0 2 1 0 2]
             ["Delaunay 局部加密倍率" 1.0 4.0 0.1 2.5 1.0]]
  :code ";; Clojure · 2.3 Kirsch 圆孔应力与 DEM / mDEM 势能 · fem-ai.algo.topic2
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
                    (* traction-error traction-error))}))"})

;; #### 数值演算 · 无限板圆孔、能量极小值与 MT2.0 载荷路径
;;
;; 在远场沿 $x$ 单轴拉伸的无限板上，孔边 $r=a$ 有 $\sigma_{rr}=\tau_{r\theta}=0$，
;; $\sigma_{\theta\theta}/\sigma_\infty=1-2\cos(2\theta)$。极角从载荷方向量起，故 $90^\circ$ 与 $270^\circ$ 处的拉应力集中系数为 3。
;; 下方势能演算采用教学杆 $E=A=L=T=1$，试探位移 $u(x)=ax$。用中点积分计算
;; $\Pi=\int_0^1 \tfrac12 EA(u')^2\,dx-Tu(1)$，沿 $a$ 扫描。有解析极小值 $a=1$、$\Pi=-1/2$。
;;
;; MT2.0 对照直接读取有限元载荷路径。按原有采样顺序对 $F\,d\delta$ 作梯形积分，单位 $\mathrm{kN\,mm}=\mathrm J$。
;; 该值是采样路径的外力功，杆的 $\Pi$ 是给定末端力时的总势能。要从 MT2.0 获得局部集中系数，
;; 还需在相同载荷步提取孔边环向应力和事先定义的名义应力，并报告有限宽度与缺口几何。

^{::clerk/visibility {:code :show :result :show}}
(let [radius 1.0
      kirsch (mapv (fn [degrees]
                     (let [theta (Math/toRadians degrees)
                           stress (algo2/kirsch-plate-hole-stress 1.0 radius radius theta)]
                       {:theta degrees :ratio (:kt stress)}))
                   (range 361))
      rod-potential (fn [slope]
                      (let [elements 32
                            point {:weight (/ 1.0 elements)
                                   :strain [slope 0.0 0.0]
                                   :stress [slope 0.0 0.0]}]
                        (algo2/dem-potential-energy (repeat elements point) slope)))
      trials (mapv (fn [j]
                     (let [slope (/ j 20.0)]
                       {:slope slope :potential (rod-potential slope)}))
                   (range 41))
      optimum (apply min-key :potential trials)
      {:keys [curve peak_force_kn]} (:mt20_notch (gmp/load-bundle))
      curve-peak (apply max (map :force_kn curve))
      sampled-work (reduce + (for [[a b] (partition 2 1 curve)]
                               (* 0.5 (+ (:force_kn a) (:force_kn b))
                                  (- (:disp_mm b) (:disp_mm a)))))]
  (clerk/col
   (v/vl-chart
    {:title "Kirsch 圆孔边界 · 拉应力集中"
     :height 220
     :data {:values kirsch}
     :mark {:type "line" :color "#217d76" :strokeWidth 2.4}
     :encoding {:x {:field "theta" :type "quantitative" :title "孔边极角 θ（°）"
                    :axis {:values [0 90 180 270 360]}}
                :y {:field "ratio" :type "quantitative" :title "σθθ / σ∞"}
                :tooltip [{:field "theta" :type "quantitative" :title "角度（°）"}
                          {:field "ratio" :type "quantitative" :title "应力比" :format ".3f"}]}})
   (v/vl-chart
    {:title "位移 DEM 教学杆 · 势能扫描"
     :height 185
     :data {:values trials}
     :mark {:type "line" :color "#946515" :point true}
     :encoding {:x {:field "slope" :type "quantitative" :title "试探位移斜率 a"}
                :y {:field "potential" :type "quantitative" :title "无量纲势能 Π"}
                :tooltip [{:field "slope" :type "quantitative" :title "a"}
                          {:field "potential" :type "quantitative" :title "Π" :format ".4f"}]}})
   (clerk/table
    (clerk/use-headers
     [["演算或数据来源" "复核量" "结果"]
      ["无限板圆孔" "最大环向应力比 Kₜ" (apply max (map :ratio kirsch))]
      ["无量纲教学杆" "势能极小点 [a, Π]" [(:slope optimum) (:potential optimum)]]
      ["GMP-ISE MT2.0" "采样峰值 / 汇总峰值（kN）"
       (format "%.5f / %.2f" curve-peak peak_force_kn)]
      ["GMP-ISE MT2.0" "采样载荷路径外力功（J）" (format "%.5f" sampled-work)]]))))

(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :mt20_notch)]
  (v/fea-verification-card
   {:fea-key :mt20_notch
    :title "MT2.0 非对称双缺口+圆孔异形试样（多轴应力集中）"
    :note "在缺口与孔边寻找应力集中区。核验应力网络时，应在相同几何、边界和载荷下逐点比较。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; #### Day 5 回访 · 从局部峰值转向裂尖参量
;;
;; 用 SENB 三点弯试样复习局部验证。线弹性 I 型裂尖场领先项满足
;; $\sigma_{ij}\sim K_I f_{ij}(\theta)/\sqrt{2\pi r}$。围绕裂尖取不同积分路径，检查 $J$ 是否趋于稳定，
;; 并记录相应载荷步。用稳定的 $J$ 与 $K_I$ 评估网格加密效果。

(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :senb_fracture)]
  (v/fea-verification-card
   {:fea-key :senb_fracture
    :title "GMP-ISE · SENB 三点弯裂尖复核"
    :note "查看 Al-6061-T6 裂尖云图与载荷–位移记录。在线弹性、给定平面条件下用 J = KⅠ²/E′ 复核同一载荷步的裂尖参量。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

(v/quiz-card
 {:id "t2-dem-mixed"
  :title "随堂自测 · DEM / mDEM"
  :question "MT2.0 位移和总能量已趋于稳定，怎样核验 mDEM 给出的缺口峰值应力？"
  :options ["将孔口峰值统一设为远场应力的三倍"
            "仅增加离缺口很远的训练点"
            "缺口附近逐级加密积分点，检查本构、牵引和同工况的局部应力"
            "只比较两条总反力曲线的峰值"]
  :answer-idx 2
  :explanation "总能量积分会弱化小区域的局部误差。应固定几何、载荷步和抽样路径，分别检查局部应力与混合输出的相容性。Kirsch 的系数 3 对应无限板单圆孔。"})

;; ## Day 4 · 扩散反演、因果权重与反应–扩散
;;
;; ### 2.4 Terzaghi 固结 · 弱式识别与 Causal PINN
;;
;; 在排水面 $z=0$ 令超静孔压为零，底面 $z=H_d$ 不透水，内部初始孔压为 $u_0$。
;; 固结系数 $c_v$ 具有面积除以时间的单位。以排水距离 $H_d$ 定义时间因子 $T_v$，曲线可用于比较不同尺寸和材料。
;;
;; $$
;; \begin{aligned}
;; \partial_t u &= c_v\partial_{zz}u,\qquad u(0,t)=0,\quad \partial_z u(H_d,t)=0,\\
;; \int_0^{H_d}\phi\,\partial_t u\,dz
;; &=-c_v\int_0^{H_d}\phi'\partial_z u\,dz,\qquad \phi(0)=0,\\
;; T_v &= \frac{c_v t}{H_d^2},\\
;; U(T_v)&=1-\frac{8}{\pi^2}\sum_{m=0}^\infty
;; \frac{\exp[-(2m+1)^2\pi^2T_v/4]}{(2m+1)^2}.
;; \end{aligned}
;; $$
;;
;; 进一步选用满足相容边界约束的平滑检验函数，可将更多导数移给检验函数，再用稀疏回归筛选候选项。
;; 圆柱绕流可在同一时空点输出速度、压力、应力，联合约束 $\nabla\cdot\mathbf u=0$、
;; $\rho(\partial_t\mathbf u+\mathbf u\cdot\nabla\mathbf u)=\nabla\cdot\sigma$ 和
;; $\sigma=-pI+\mu(\nabla\mathbf u+\nabla\mathbf u^\top)$。
;;
;; 因果权重处理训练顺序。时间片按 $t_1<\cdots<t_M$ 排列，当前片的权重只使用此前的残差。
;;
;; $$
;; \begin{aligned}
;; w_i&=\exp\!\left(-\varepsilon\sum_{k=1}^{i-1}\mathcal L_r(t_k)\right),\\
;; \mathcal L_{\mathrm{causal}}&=\frac{1}{M}\sum_{i=1}^M
;; \operatorname{stopgrad}(w_i)\,\mathcal L_r(t_i).
;; \end{aligned}
;; $$
;;
;; 首片权重始终为 1。固定权重计算梯度，后续片的局部残差梯度乘以 $w_i/M$，早期残差下降后，后段权重随之回升。

(v/interactive-lab
 {:id "2.4"
  :day "专题二 · Day 4 上午"
  :title "固结渗流弱形式发现、混合变量层流与因果权重 Causal PINN"
  :kernel "consolidation_causal_pinn"
  :topic 2
  :animated? true
  :lead "固结系数控制孔压消散速度。弱形式可减小直接对带噪数据求导的影响，因果加权则用早期残差调节后续时间片的训练权重。两种方法处理不同的误差来源。"
  :formula "\\begin{aligned}\\partial_t u&=c_v\\,\\partial_{zz}u,\\qquad T_v=\\frac{c_v t}{H_d^2},\\\\[3pt] w_i&=\\exp\\!\\left(-\\varepsilon\\sum_{k=1}^{i-1}\\mathcal L_r(t_k)\\right),\\qquad w_1=1.\\end{aligned}"
  :guide "先固定噪声比较两种反演，再把 ε 从零调高。早期残差较大时，最后一个时间片还能获得多少梯度？"
  :syllabus ["稀疏回归（L0/L1/L2）与弱形式科学发现：试探函数、相容性条件与强/弱形式抗噪对比"
              "Terzaghi 固结渗流正反问题建模与 Clojure 傅里叶级数核对"
              "不可压缩层流圆柱绕流：混合变量（速度-压力-应力）PINN 提升可训练性"
              "CMAME 因果关系 PINN（Respecting Causality）：指数权重与固定权重梯度"]
  :sliders [["土体固结系数 c_v" 0.2 2.5 0.1 1.0 1.8]
             ["因果权重强度 ε" 0.0 5.0 0.2 2.4 0.0]
             ["孔压观测噪声 (%)" 0.0 12.0 0.5 4.0 10.0]]
  :code ";; Clojure · 2.4 Terzaghi 傅里叶固结与 Causal PINN · fem-ai.algo.topic2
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
     :loss-gradients (mapv #(/ % slices) weights)}))"})

;; #### 数值演算 · 平均固结度与时间片权重
;;
;; 取 $c_v=H_d=u_0=1$，在半深处求孔压，第一张图读取同一解的平均固结度 $U$。
;; $T_v=0$ 时直接取初值，其余点用 96 项级数。$T_v\approx0.197$ 时约为 50% 固结，$T_v\approx0.848$ 时约为 90%。
;; 第二张图给各时间片指定一组残差，三条曲线分别固定 $\varepsilon=0,2.4,5$。将残差序列第一项调小，观察其对所有后续权重的影响。

^{::clerk/visibility {:code :show :result :show}}
(let [consolidation (mapv (fn [j]
                            (let [t (/ j 100.0)
                                  {:keys [tv U]} (algo2/terzaghi-consolidation-u 0.5 t 1.0 1.0 1.0 96)]
                              {:tv tv :degree (* 100.0 U)}))
                          (range 151))
      residuals [0.55 0.25 0.19 0.13 0.08 0.05 0.03 0.02]
      previous-loss (vec (reductions + 0.0 (butlast residuals)))
      weights (vec (for [epsilon [0.0 2.4 5.0]
                         :let [w (algo2/causal-pinn-weights residuals epsilon)]
                         [i weight] (map-indexed vector w)]
                     {:slice (inc i) :loss (residuals i) :previous (previous-loss i)
                      :epsilon (str "ε = " epsilon) :weight weight}))]
  (clerk/col
   (v/vl-chart
    {:title "Terzaghi 单面排水 · 平均固结度"
     :height 200
     :data {:values consolidation}
     :mark {:type "line" :color "#217d76" :strokeWidth 2.4}
     :encoding {:x {:field "tv" :type "quantitative" :title "时间因子 Tᵥ"}
                :y {:field "degree" :type "quantitative" :title "固结度 U（%）"
                    :scale {:domain [0 100]}}
                :tooltip [{:field "tv" :type "quantitative" :format ".2f"}
                          {:field "degree" :type "quantitative" :title "U（%）" :format ".2f"}]}})
   (v/vl-chart
    {:title "因果 PINN · 早期残差如何限制后段权重"
     :height 195
     :data {:values weights}
     :mark {:type "line" :point true}
     :encoding {:x {:field "slice" :type "ordinal" :title "时间片 i"}
                :y {:field "weight" :type "quantitative" :title "训练权重 wᵢ"
                    :scale {:domain [0 1]}}
                :color {:field "epsilon" :type "nominal" :title "因果强度"}
                :tooltip [{:field "epsilon" :type "nominal" :title "因果强度"}
                          {:field "slice" :type "ordinal" :title "时间片"}
                          {:field "previous" :type "quantitative" :title "此前累计残差" :format ".2f"}
                          {:field "loss" :type "quantitative" :title "当前残差" :format ".2f"}
                          {:field "weight" :type "quantitative" :title "wᵢ" :format ".3f"}]}})))

;; #### 独立工程对照 · GH4169 650°C/520 MPa 高温持久蠕变实算（GB/T 2039）

(let [result (:creep (gmp/load-bundle))]
  (clerk/table
   {"GMP-ISE 分析输出" ["试验温度（°C）", "恒定应力（MPa）", "蠕变持久断裂时间（h）"]
    "结果"
    [(:temperature_c result) (:applied_stress_mpa result) (:rupture_time_hr result)]}))

(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :thermal_3d)]
  (v/fea-verification-card
   {:fea-key :thermal_3d
    :title "GH4169 高温合金 650°C 热-结构全耦合三维云图"
    :note "蠕变寿命来自恒温恒应力分析。下方热力加载曲线用于对照，横坐标为位移，不能据此读取持久时间。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ### 2.5 PeRCNN · 卷积差分模板与 Π-Block
;;
;; Gray–Scott 模型中的 $uv^2$ 在两个方程中符号相反，表示同一反应对两组分的消耗与生成。
;; 局部反应与扩散共同决定图案，$F$ 补给 $u$，$F+k$ 从系统中移除 $v$。
;;
;; $$
;; \begin{aligned}
;; \partial_t u &= D_u\Delta u-uv^2+F(1-u),\\
;; \partial_t v &= D_v\Delta v+uv^2-(F+k)v,\\
;; K_\Delta &= \frac{1}{h^2}\begin{bmatrix}0&1&0\\1&-4&1\\0&1&0\end{bmatrix},\\
;; \mathbf q^{n+1}&=\mathbf q^n+\Delta t\bigl(D(K_\Delta*\mathbf q^n)+\mathcal R_\theta(\mathbf q^n)\bigr).
;; \end{aligned}
;; $$
;;
;; 固定卷积模板将空间微分算子写入网络。Π-Block 的三个 $1\times1$ 通道分别取 $u,v,v$，逐点相乘就得到 $uv^2$。
;; 候选通道也可学习，再用稀疏回归识别反应项。在二维等间距网格，纯扩散显式 Euler 的限制为
;; $\Delta t\max(D_u,D_v)/h^2\le 1/4$。反应项可能要求进一步缩小步长。
;; 比较 $\Delta t$ 与 $\Delta t/2$ 时，保持相同的物理终止时间、初始扰动和边界条件。
;; 参考代码从同一初始场分别以 0.2 和 0.1 推进 50 与 100 步，计算终点浓度场的均方差。也可进一步比较图案位置。

(v/interactive-lab
 {:id "2.5"
  :day "专题二 · Day 4 下午"
  :title "物理编码循环卷积网络（PeRCNN & Π-Block 反应-扩散）"
  :kernel "percnn_reaction_diffusion"
  :topic 2
  :animated? true
  :lead "Gray–Scott 模型将扩散与局部反应分开。PeRCNN 用固定卷积近似拉普拉斯算子，用乘积块表示 uv² 等非线性项。时间步长仍须满足离散稳定性要求。"
  :formula "\\begin{aligned}\\partial_t u&=D_u\\Delta u-uv^2+F(1-u),\\\\[3pt] \\partial_t v&=D_v\\Delta v+uv^2-(F+k)v.\\end{aligned}"
  :guide "保持扩散系数不变，分别调整供给率和消耗率。斑点何时连成条纹？减半时间步长后图案是否保持？"
  :syllabus ["反应-扩散（Reaction–Diffusion）时空动力学建模"
              "物理编码网络（PeRCNN）架构：固定有限差分卷积核硬编码空间微分算子"
              "Π-Block 普适多项式逼近：并行 1×1 卷积逐元素相乘精确表达 u·v² 等非线性项"
              "稀疏方程发现与物理归纳偏置对外推误差的影响"]
  :sliders [["进料速率 F" 0.015 0.065 0.001 0.036 0.054]
             ["反应衰减率 k" 0.045 0.070 0.001 0.060 0.062]
             ["扩散系数缩放 D" 0.6 1.4 0.05 1.0 1.2]]
  :code ";; Clojure · 2.5 PeRCNN 周期卷积与 Gray–Scott Π-Block · fem-ai.algo.topic2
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
     :v-mse (/ v-error cells)}))"})

;; #### 数值演算 · 同一终止时刻的步长复核
;;
;; 在 $24\times24$ 周期网格中央扰动 $6\times6$ 个格点。两个通道都从同一初值推进至 $t=10$。
;; 表中给出两种步长的结果之差，细步长解本身也有离散误差。

^{::clerk/visibility {:code :show :result :show}}
(let [size 24
      field (fn [outside inside]
              (mapv (fn [i]
                      (mapv (fn [j]
                              (if (and (<= 9 i 14) (<= 9 j 14)) inside outside))
                            (range size)))
                    (range size)))
      initial [(field 1.0 0.5) (field 0.0 0.25)]
      simulate (fn [steps]
                 (let [params {:du 0.16 :dv 0.08 :feed 0.036 :kill 0.060
                               :dx 1.0 :dt (/ 10.0 steps)}]
                   (nth (iterate #(algo2/gray-scott-pi-step % params) initial) steps)))
      mse (fn [a b]
            (let [errors (map - (mapcat identity a) (mapcat identity b))]
              (/ (reduce + (map #(* % %) errors)) (* size size))))
      differences (mapv mse (simulate 50) (simulate 100))]
  (clerk/table
   {"浓度场" ["u" "v"]
    "步长 0.2 与 0.1 的均方差" (mapv #(format "%.6e" %) differences)}))

;; #### 独立工程对照 · 35 MPa 临氢慢应变速率拉伸（GB/T 34542）实算

(let [result (:hydrogen (gmp/load-bundle))]
  (clerk/table
   {"GMP-ISE 分析输出" ["空气中伸长率（%）", "临氢伸长率（%）", "伸长率氢脆指标（%）"]
    "结果"
    [(:air_elongation_pct result) (:h2_elongation_pct result) (:hei_elongation_pct result)]}))

(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :mt20_notch)]
  (v/fea-verification-card
   {:fea-key :mt20_notch
    :title "MT2.0 非对称双缺口+圆孔异形试样（多轴应力集中）"
    :note "临氢与空气环境下的伸长率差异可用于量化氢脆。Gray–Scott 演示仅用来理解反应和扩散的竞争。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

(v/quiz-card
 {:id "t2-causal-percnn"
  :title "随堂自测 · Causal PINN / PeRCNN"
  :question "早期 PINN 残差偏大，PeRCNN 显式更新又出现网格振荡。哪组处理各自针对对应机制？"
  :options ["因果权重扩大后期梯度，PeRCNN 增加时间步长"
            "两种方法都仅增加训练轮数"
            "用因果权重修正空间模板，用卷积核调整时间片的采样顺序"
            "依据已有残差降低后期片权重，缩小 PeRCNN 步长并做同终止时间复核"]
  :answer-idx 3
  :explanation "因果权重调节各时间片的训练梯度。PeRCNN 显式更新的稳定性取决于扩散尺度、网格、步长和反应项。"})

;; ## Day 5 · 从单次求解到函数算子与量子门
;;
;; ### 2.6 DeepONet · 载荷到简支梁挠度
;;
;; Branch 编码输入函数在固定传感点上的采样，Trunk 给出查询坐标的基函数值。
;; 训练完成后，更换整个载荷函数，只需重算传感向量和 Branch 输出。验证集应留出完整载荷函数。
;;
;; $$
;; \begin{aligned}
;; G_\theta(f)(y)&=\sum_{k=1}^p b_k\bigl(f(x_1),\ldots,f(x_m)\bigr)t_k(y)+b_0,\\
;; EI\,u^{(4)}(y)&=f(y),\qquad u(0)=u(L)=u''(0)=u''(L)=0,\\
;; f(x)&=\sum_{k=1}^p a_k\sin(k\pi x/L),\\
;; t_k(y)&=\sin(k\pi y/L),\qquad b_k=\frac{a_k}{EI(k\pi/L)^4}.
;; \end{aligned}
;; $$
;;
;; 对同幅载荷，三阶模态的挠度系数为一阶的 $1/81$。下面用解析模态构造固定的 Branch 和 Trunk，
;; 展示与 DeepONet 相同的内积接口。Physics-Informed DeepONet 可用边界约束和 PDE 残差训练跨载荷的算子。
;; FNO 则通过频域层在场之间传递信息。比较这些模型时，可记录留出载荷误差、有效模态区间和在线推理成本。

(v/interactive-lab
 {:id "2.6"
  :day "专题二 · Day 5 上午"
  :title "DeepONet 神经算子（Branch × Trunk 算子学习）"
  :kernel "deeponet_operator"
  :topic 2
  :animated? false
  :lead "DeepONet 的分支网络读取载荷在传感点的值，主干网络读取查询坐标。两组输出的内积给出该位置的响应。判断泛化能力时，应留出完整的载荷函数。"
  :formula "\\begin{aligned}\\mathbf f&=\\bigl(f(x_1),\\ldots,f(x_m)\\bigr),\\\\[3pt] G_\\theta(f)(y)&=\\bigl\\langle\\mathbf b(\\mathbf f),\\mathbf t(y)\\bigr\\rangle+b_0\\\\[3pt] &=\\sum_{k=1}^{p}b_k(\\mathbf f)\\,t_k(y)+b_0.\\end{aligned}"
  :guide "逐一改变三个载荷模态。为何同幅高频分量对简支梁挠度的贡献更小？考虑四阶导数带来的频率因子。"
  :syllabus ["用 Clojure 构造固定分支与主干，复核载荷到挠度的算子"
              "DeepONet 奠基论文（Nature Machine Intelligence 2021）：泛函逼近定理与算子范式"
              "Branch Net（输入函数传感器采样编码）× Trunk Net（输出查询坐标基函数）内积架构"
              "Physics-Informed DeepONet（Science Advances）以及与 PINN、FNO/PINO 的角色边界"]
  :sliders [["一阶模态载荷幅值 a₁" -2.0 2.0 0.05 1.4 -1.2]
             ["二阶反对称荷载 a₂" -2.0 2.0 0.05 0.6 1.8]
             ["三阶高频荷载 a₃" -2.0 2.0 0.05 -0.4 1.2]]
  :code ";; Clojure · 2.6 DeepONet 的 Branch × Trunk 内积 · fem-ai.algo.topic2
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
    (mapv (fn [y] {:y y :deflection (deflection y)}) [0.0 0.25 0.5 0.75 1.0])))"})

;; #### 数值演算 · 固定分支和主干，换载荷即推理
;;
;; 取 $L=1$ m、$EI=1$ N·m²，传感器位于 $x_j=jL/(m+1)$。离散正弦基在这些节点正交，
;; 故 $a_k=\frac{2}{m+1}\sum_{j=1}^{m}f(x_j)\sin(k\pi x_j/L)$。
;; 将投影系数与柔度合并为 Branch 的线性权重。查询坐标先映射到正弦基，空的 Trunk 层直接返回这组特征。
;; 前两个载荷在三模态空间中，第三个含传感器可分辨的四阶模态，
;; 三模态 Branch 会丢弃它。表中误差以列出的解析载荷模态计算参考解。

^{::clerk/visibility {:code :show :result :show}}
(let [length 1.0
      ei 1.0
      sensor-count 9
      sensors (mapv #(/ (* length %) (inc sensor-count)) (range 1 (inc sensor-count)))
      retained-modes (range 1 4)
      mode (fn [k x] (Math/sin (/ (* k Math/PI x) length)))
      compliance (fn [k] (/ 1.0 (* ei (Math/pow (/ (* k Math/PI) length) 4))))
      inner-product (fn [a b] (reduce + (map * a b)))
      branch-row (fn [k]
                   (let [scale (* (/ 2.0 (inc sensor-count)) (compliance k))]
                     (mapv #(* scale (mode k %)) sensors)))
      model {:branch [{:weights (mapv branch-row retained-modes)
                       :bias (vec (repeat (count retained-modes) 0.0))}]
             :trunk [] :bias 0.0}
      trunk (fn [y] (mapv #(mode % y) retained-modes))
      cases [{:label "载荷 A · 低阶组合" :amplitudes [1.4 0.6 -0.4]}
             {:label "载荷 B · 反向组合" :amplitudes [-1.2 1.8 1.2]}
             {:label "载荷 C · 含四阶" :amplitudes [0.6 -0.4 0.2 2.0]}]
      coordinates (mapv #(* length (/ % 120.0)) (range 121))
      evaluations
      (mapv (fn [{:keys [label amplitudes]}]
              (let [indices (range 1 (inc (count amplitudes)))
                    shape (fn [x] (map #(mode % x) indices))
                    samples (mapv #(inner-product amplitudes (shape %)) sensors)
                    reference (fn [y]
                                (inner-product (map * amplitudes (map compliance indices))
                                               (shape y)))]
                (mapv (fn [y]
                        {:load label :y y
                         :predicted (* 1000.0 (algo2/deeponet-eval model samples (trunk y)))
                         :reference (* 1000.0 (reference y))})
                      coordinates)))
            cases)]
  (clerk/col
   (v/vl-chart
    {:title "固定算子 · 新载荷的挠度推理"
     :height 235
     :data {:values (vec (mapcat identity evaluations))}
     :mark {:type "line" :strokeWidth 2.4}
     :encoding {:x {:field "y" :type "quantitative" :title "查询坐标 y（m）"}
                :y {:field "predicted" :type "quantitative" :title "预测挠度（mm）"}
                :color {:field "load" :type "nominal" :title "输入载荷" :legend {:orient "bottom"}}
                :tooltip [{:field "load" :type "nominal" :title "输入载荷"}
                          {:field "y" :type "quantitative" :format ".3f"}
                          {:field "predicted" :type "quantitative" :title "算子（mm）" :format ".5f"}
                          {:field "reference" :type "quantitative" :title "解析参考（mm）" :format ".5f"}]}})
   (clerk/table
    {"留出载荷" (mapv :label cases)
     "查询点最大绝对误差（mm）"
     (mapv (fn [rows]
             (format "%.3e" (apply max (map #(abs (- (:predicted %) (:reference %))) rows))))
           evaluations)})))

;; #### 独立工程对照 · ISO 16842 平面双轴屈服面（Hill48 vs. von Mises）

(let [result (:yield_locus (gmp/load-bundle))]
  (clerk/table
   {"GMP-ISE 分析输出" ["平均厚向异性 r̄", "等双轴强化比 σb/σ₀", "载荷路径数"]
    "结果"
    [(:r_bar result) (:equibiaxial_ratio result) (count (:test_paths result))]}))

(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :biaxial_3d)]
  (v/fea-verification-card
   {:fea-key :biaxial_3d
    :title "ISO 16842 3D 十字双轴等双轴拉伸（SS304, β=1.0）"
    :note "把各向异性参数视为输入，把整个屈服轨迹视为输出。验证算子时可留出一组完整的材料参数。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

;; ### 2.7 Codex 科研复核 · 复数态、量子门与 Bloch 球
;;
;; 写下基线、一次只改一项假设，并用模型独立于实现的恒等式复核结果。对归一化单比特，
;; $\alpha=\cos(\theta/2)$、$\beta=e^{i\phi}\sin(\theta/2)$。计算基概率由模平方给出，相对相位体现在 Bloch 球横向坐标中。
;;
;; $$
;; \begin{aligned}
;; |\psi\rangle&=\alpha|0\rangle+\beta|1\rangle,\\
;; P(0)&=|\alpha|^2,\qquad P(1)=|\beta|^2,\\
;; (x,y,z)&=\bigl(2\Re(\bar\alpha\beta),\,2\Im(\bar\alpha\beta),\,|\alpha|^2-|\beta|^2\bigr).
;; \end{aligned}
;; $$
;;
;; $$
;; \begin{aligned}
;; H&=\frac{1}{\sqrt{2}}\begin{bmatrix}1&1\\1&-1\end{bmatrix},&
;; X&=\begin{bmatrix}0&1\\1&0\end{bmatrix},\\[4pt]
;; Y&=\begin{bmatrix}0&-i\\i&0\end{bmatrix},&
;; Z&=\begin{bmatrix}1&0\\0&-1\end{bmatrix}.
;; \end{aligned}
;; $$
;;
;; 门以 $\psi'=U\psi$ 作用于列向量，$U^\dagger U=I$ 保证范数守恒。$Z$ 改变相对相位，
;; 随后的 $H$ 能把这个差异转成计算基概率差异。双缝干涉中的交叉项
;; $2\Re(\bar\psi_1 e^{i\Delta}\psi_2)$ 同样来自先相加振幅再求模平方。
;; 双比特 CNOT 在控制比特为 $1$ 时翻转目标，和单比特门 $H$ 组合可从 $|00\rangle$ 制备
;; $(|00\rangle+|11\rangle)/\sqrt 2$。

(v/interactive-lab
 {:id "2.7"
  :day "专题二 · Day 5 下午"
  :title "多模型 Codex 科研协作闭环 & 量子计算入门（Bloch 球）"
  :kernel "codex_quantum_bloch"
  :topic 2
  :animated? true
  :quantum-gates? true
  :lead "用 Codex 编写门矩阵后，可用归一性和连续两次施门的结果复核代码。Bloch 球上，极角决定计算基测量概率，方位角记录相对相位。双缝条纹则展示了相位如何改变干涉。"
  :formula "\\begin{aligned}|\\psi\\rangle&=\\cos\\!\\left(\\frac{\\theta}{2}\\right)|0\\rangle+e^{i\\phi}\\sin\\!\\left(\\frac{\\theta}{2}\\right)|1\\rangle,\\\\[3pt] P(x)&=\\bigl|\\psi_1(x)+e^{i\\Delta}\\psi_2(x)\\bigr|^2.\\end{aligned}"
  :guide "重置后依次施加 H、Z、H，每一步的 P(1) 是多少？拖动球面只改变视角。再把双缝相位调至 π，中央亮纹如何变化？"
  :syllabus ["DeepSeek / ChatGPT / Codex 科研分工：椭圆/抛物 PDE 代码生成、Debug 与修改复现"
              "可追踪 Codex 科研协作闭环：文献对照 → 基线最小修改 → 图表核验 → 论文方法段"
              "量子计算基础讨论（局部性、概率命题、邱奇-图灵命题）与双缝干涉几率幅"
              "量子比特（Qubit）、Bloch 球几何表示与单/双比特量子门（H, X, Y, Z, CNOT）电路"]
  :sliders [["制备极角 θ (°)" 0 180 0.01 90 180]
             ["制备相位角 φ (°)" 0 360 0.01 45 180]
             ["双缝相对相位差 Δ (rad)" 0.0 6.28 0.01 0.0 3.14]]
  :code ";; Clojure · 2.7 Codex 闭环复核、量子门与 Bloch 球 · fem-ai.algo.topic2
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
     :hzh-sequence (mapv measure sequence-states)}))"})

;; #### 数值演算 · 用复数对实现门代数
;;
;; 用 $[a,b]$ 表示 $a+ib$。前五行从 $\theta=90^\circ,\phi=45^\circ$ 的态分别施门，
;; 后四行从 $|0\rangle$ 连续施加 $H,Z,H$。逐行核对概率和为 1 及纯态 Bloch 半径为 1。
;; 再用标准基逐列验证每个门的 $U^\dagger U=I$，并检查 $HZH=X$，以同时检验符号、相位和乘法顺序。

^{::clerk/visibility {:code :show :result :show}}
(letfn [(inner-product [a b]
          (reduce algo2/complex-add (map algo2/complex-mul (map algo2/complex-conj a) b)))
        (state-row [label [alpha beta :as state]]
          (let [{:keys [p0 p1]} (algo2/born-probs state)
                [x y z] (algo2/bloch-coords state)]
            [label
             (apply format "[%.4f, %.4f]" alpha)
             (apply format "[%.4f, %.4f]" beta)
             (apply format "(%.4f, %.4f, %.4f)" (map #(if (< (abs %) 1.0e-12) 0.0 %) [x y z]))
             (format "%.4f" p0)
             (format "%.4f" p1)
             (format "%.4f" (+ p0 p1))
             (format "%.4f" (Math/sqrt (+ (* x x) (* y y) (* z z))))]))]
  (let [zero [0.0 0.0], one [1.0 0.0]
        gates [["H" algo2/gate-H] ["X" algo2/gate-X] ["Y" algo2/gate-Y] ["Z" algo2/gate-Z]]
        amplitudes (algo2/qubit-from-angles (/ Math/PI 2.0) (/ Math/PI 4.0))
        basis [[one zero] [zero one]]
        hzh (fn [state]
              (reductions (fn [psi gate] (algo2/apply-gate gate psi))
                          state [algo2/gate-H algo2/gate-Z algo2/gate-H]))
        near? (fn [a b] (every? #(< (abs %) 1.0e-12) (map - (flatten a) (flatten b))))
        unitarity (mapv (fn [[label gate]]
                          (let [[a b] (mapv #(algo2/apply-gate gate %) basis)]
                            [label (if (and (near? (inner-product a a) one)
                                            (near? (inner-product b b) one)
                                            (near? (inner-product a b) zero))
                                     "通过" "未通过")]))
                        gates)
        hzh-is-x? (every? #(near? (last (hzh %)) (algo2/apply-gate algo2/gate-X %)) basis)
        rows (concat [(state-row "制备态" amplitudes)]
                     (map (fn [[label gate]] (state-row label (algo2/apply-gate gate amplitudes))) gates)
                     (map state-row ["|0⟩" "H|0⟩" "ZH|0⟩" "HZH|0⟩"] (hzh (first basis))))]
    (clerk/col
     {::clerk/width :wide}
     (clerk/table
      (clerk/use-headers
       (into [["操作" "α [Re, Im]" "β [Re, Im]" "Bloch (x, y, z)" "P(|0⟩)" "P(|1⟩)" "概率和" "半径"]]
             rows)))
     (clerk/table
      (clerk/use-headers
       (into [["门代数校验" "结果"]]
             (conj unitarity ["HZH = X" (if hzh-is-x? "通过" "未通过")])))))))

(let [{:keys [mcp-case mcp-field]} (gmp/specimen-meta :biaxial_3d)]
  (v/fea-verification-card
   {:fea-key :biaxial_3d
    :title "ISO 16842 3D 十字双轴等双轴拉伸（SS304, β=1.0）"
    :note "用独立双轴算例练习科研复核。比较采样峰值与汇总值，并检查采样是否覆盖了求解器的峰值时刻。"
    :mcp-case mcp-case
    :mcp-field mcp-field}))

(let [{:keys [curve peak_force_kn]} (:biaxial_3d (gmp/load-bundle))
      sampled-peak (apply max (map :force_kn curve))]
  (clerk/table
   {"双轴算例复核量" ["曲线采样峰值" "求解汇总峰值" "汇总值减采样值"]
    "载荷（kN）" (mapv #(format "%.4f" %)
                   [sampled-peak peak_force_kn (- peak_force_kn sampled-peak)])}))

(v/quiz-card
 {:id "t2-operator-quantum"
  :title "随堂自测 · DeepONet / 量子门"
  :question "DeepONet 切换载荷后查询原位置。另一实验从 |0⟩ 出发依次施加 H、Z、H。哪组结果正确？"
  :options ["重新编码 Branch，原位置的 Trunk 向量可复用。量子测量 P(|1⟩)=1"
            "保留 Branch，重新计算原位置的 Trunk。量子测量 P(|1⟩)=1/2"
            "每次查询都重新训练算子。量子测量 P(|1⟩)=0"
            "固定 Branch 与 Trunk，只改偏置。量子测量 P(|1⟩)=1"]
  :answer-idx 0
  :explanation "Branch 随传感点载荷改变，Trunk 只依赖查询位置。H 把 |0⟩ 变成 |+⟩，Z 把 |+⟩ 变成 |−⟩，最后的 H 得到 |1⟩。"})

;; **课后复核**　任选一个实验，记录输入、边界条件、参考解与误差度量。修改一个参数后重做对照，写明误差的来源和适用范围。
