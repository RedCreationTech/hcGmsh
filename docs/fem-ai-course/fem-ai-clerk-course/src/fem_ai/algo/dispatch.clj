(ns fem-ai.algo.dispatch
  "Bounded, deterministic numerical experiments for the course sliders."
  (:require [cheshire.core :as json]
            [fem-ai.algo.topic1 :as algo1]
            [fem-ai.algo.topic2 :as algo2]
            [fem-ai.algo.topic3 :as algo3]
            [fem-ai.gmp-mcp :as gmp])
  (:import [com.sun.net.httpserver HttpExchange HttpHandler HttpServer]
           [java.net InetSocketAddress]
           [java.nio.charset StandardCharsets]
           [java.util Locale]))

(def ^:private engine (str "JVM Clojure " (clojure-version)))

(defn- sq [x] (* x x))
(defn- mean [xs] (/ (reduce + 0.0 xs) (count xs)))
(defn- finite? [x] (and (number? x) (Double/isFinite (double x))))

(defn- report [primary extra & metrics]
  (let [result (into extra (map (fn [[k _ v]] [k v])) metrics)]
    (when-not (every? finite? (flatten (vals result)))
      (throw (ArithmeticException. "Non-finite lab result")))
    {:fn-name (str (symbol primary))
     :result result
     :kpis (mapv (fn [[_ label value]]
                   {:k label :v (String/format Locale/ROOT "%.4g" (object-array [(double value)]))})
                 metrics)}))

;; Topic 1

(defn- crane [[tonnes speed rigidity rope] {:keys [t]}]
  (let [mass (* 1000.0 tonnes)
        {:keys [trajectory peak-tip-deflection peak-swing-angle peak-base-moment]}
        (algo1/simulate-crane-mbd
         {:height 10.0 :EI (* 3.6e8 rigidity) :modal-mass 30000.0
          :load-mass mass :rope-length rope :damping 9000.0
          :force (fn [s] (* mass speed (Math/exp (- s))))
          :duration 8.0 :dt 0.04})
        frame (trajectory (int (* t (dec (count trajectory)))))]
    (report #'algo1/simulate-crane-mbd {}
            [:tip-mm "当前挠度 (mm)" (* 1000 (:tip-deflection frame))]
            [:peak-mm "峰值挠度 (mm)" (* 1000 peak-tip-deflection)]
            [:swing-deg "峰值摆角 (°)" (Math/toDegrees peak-swing-angle)]
            [:moment-kn-m "基底弯矩峰值 (kN·m)" (* 0.001 peak-base-moment)])))

(defn- sine [x] (Math/sin (* Math/PI x)))

(defn- surrogate [[n noise length-scale model] _]
  (let [xs (mapv #(vector (/ (double %) (dec n))) (range n))
        truth (fn [x] (+ (* 0.35 x) (sine x)))
        sigma (* 0.05 noise)
        ys (mapv (fn [i [x]] (+ (truth x) (* sigma (Math/sin (* 2.4 i))))) (range) xs)
        opts {:length-scale length-scale :sigma (max 1e-5 sigma)}
        gp (algo1/fit-gpr-rbf xs ys opts)
        [primary predict]
        (case (int model)
          0 [#'algo1/predict-gpr-rbf #(:mean (algo1/predict-gpr-rbf gp %))]
          1 [#'algo1/fit-svr-rbf (:predict (algo1/fit-svr-rbf xs ys (assoc opts :max-iter 6)))]
          2 [#'algo1/fit-ols (:predict (algo1/fit-ols xs ys))]
          3 [#'algo1/fit-decision-stump (:predict (algo1/fit-decision-stump xs ys))])
        holdout [0.15 0.5 0.85 1.25]
        errors (mapv #(- (predict [%]) (truth %)) holdout)]
    (report primary {}
            [:prediction "中点预测" (predict [0.5])]
            [:std "中点高斯标准差" (:std (algo1/predict-gpr-rbf gp [0.5]))]
            [:rmse "留出均方根误差" (Math/sqrt (mean (map sq errors)))]
            [:extrapolation "外推误差" (peek errors)])))

(defn- frame-stiffness [span height]
  (* (/ 30000.0 (Math/pow height 3.0))
     (- 24.0 (/ 72.0 (+ 4.0 (* 4.0 (/ height span)))))))

(defn- frame-features [[_ height force :as row] guided]
  (if (zero? guided) row
      (conj row (/ (* force (Math/pow height 3.0)) 30000.0))))

;; Fixed training designs are independent of the query. Reuse their fitted trees.
(def ^:private frame-models
  (let [rows (vec (for [l [3.0 6.0 9.0] h [2.5 4.0 5.0 6.0] f [20.0 100.0 220.0]] [l h f]))
        ys (mapv (fn [[l h f]] (+ (/ f (frame-stiffness l h)) (* 0.0004 (Math/sin f)))) rows)]
    (mapv #(algo1/fit-gbdt (mapv (fn [row] (frame-features row %)) rows) ys
                          {:n-trees 16 :learning-rate 0.25}) [0 1])))

(defn- frame [[span height force guided] _]
  (let [k (frame-stiffness span height)
        u ((:predict (frame-models guided)) (frame-features [span height force] guided))
        [_ internal residual] (algo1/pgfe-features [[k]] [u] [force])
        loss (algo1/pgfe-equilibrium-loss [[k]] [u] [force] [(/ force k)] (/ guided (sq k)))]
    (report #'algo1/pgfe-equilibrium-loss {}
            [:drift-mm "提升树侧移 (mm)" (* 1000 u)]
            [:internal-kn "柱顶内力 (kN)" internal]
            [:residual-kn "不平衡力 (kN)" residual]
            [:loss "平衡损失" loss])))

(defn- thermal [[pe budget alpha] _]
  (let [{:keys [grid iterations]} (algo1/solve-2d-thermal-field
                                   {:nx 13 :ny 9 :velocity [pe 0.0] :tol 1e-6 :max-iter 80
                                    :boundary (fn [x y] (if (zero? x) (sine y) 0.0))})
        gradient (* 6.0 (- (get-in grid [4 7]) (get-in grid [4 5])))
        ;; Low-discrepancy probes on the unit square, in order of acquisition.
        samples (mapv #(vector (mod (* % 0.754877666) 1.0) (mod (* % 0.569840291) 1.0))
                      (range 1 (inc budget)))
        score (algo1/pgal-acquisition [0.5 0.5] (/ 1.0 (Math/sqrt budget))
                                      [gradient 0.0] samples [1.0 alpha 1.0])]
    (report #'algo1/solve-2d-thermal-field {}
            [:temperature "中心无量纲温度" (get-in grid [4 6])]
            [:gradient "中心温度梯度" gradient]
            [:score "中心采样得分" score]
            [:iterations "松弛迭代次数" iterations])))

(defn- vibration-feature [signal model]
  (let [gates (zipmap [:i :f :o :g :z :r] (repeat {:W [[0.8 0.4]] :b [0.1]}))]
    (case (int model)
      0 (reduce max (algo1/conv1d-relu signal [0.6 -0.4 0.2] 0.0))
      1 (reduce #(Math/tanh (+ (* 0.4 %1) (* 0.8 %2))) 0.0 signal)
      2 (first (:h (reduce #(algo1/lstm-step gates [%2] %1) {:h [0.0] :c [0.0]} signal)))
      3 (first (reduce #(algo1/gru-step gates [%2] %1) [0.0] signal))
      4 (reduce max (algo1/conv1d-relu signal [0.6 0.0 -0.4 0.0 0.2] 0.0)))))

(defn- vibration [[damage noise model] {:keys [t]}]
  (let [e (* 206e9 (- 1.0 (* 0.0072 damage)))
        [freq] (algo1/cantilever-modal-freqs e 8e-6 7850 0.01 2.0 1)
        signal (mapv #(+ (sine (* 2.0 freq (+ t (/ % 128.0)))) (* noise (Math/sin (* 2.3 %))))
                     (range 64))
        spectrum (algo1/dft-magnitude-spectrum signal)
        peak (apply max-key spectrum (range 1 (count spectrum)))]
    (report #'algo1/dft-magnitude-spectrum {}
            [:frequency "一阶频率 (Hz)" freq]
            [:peak-hz "主峰频率 (Hz)" (* 2 peak)]
            [:amplitude "主峰幅值" (spectrum peak)]
            [:feature "网络激活值" (vibration-feature signal model)])))

(defn- truss [[load modulus hops] _]
  (let [ea (* modulus 1e9 0.002)
        bars [[0 1] [0 2] [1 2]]
        loads [[0 0] [0 0] [0 (* -1000.0 load)]]
        {:keys [displacements axial-forces]}
        (algo1/solve-2d-truss-fem {:nodes [[0 0] [4 0] [2 2]] :loads loads
                                  :members (mapv #(conj % (* modulus 1e9) 0.002) bars)
                                  :fixed [[0 0] [0 1] [1 1]]})
        ;; Axial stiffness times the displacement projected onto each bar.
        k (/ ea (* 4.0 (Math/sqrt 2.0)))
        base (/ ea 4.0)
        edges (for [[i j attr] [[0 1 [base 0]] [0 2 [k 1]] [1 2 [k -1]]]
                    [a b] [[i j] [j i]]] [a b attr])
        message (fn [[x y] [u v] [stiff slope]]
                  (let [fx (* stiff (+ (- u x) (* slope (- v y))))]
                    [fx (* slope fx)]))
        ;; Damped Jacobi with the restrained DOFs held at zero.
        compliance [[0 0] [(/ 0.65 (+ base k)) 0] [(/ 0.65 (* 2 k)) (/ 0.65 (* 2 k))]]
        layer (fn [state]
                (let [internal (algo1/mpnn-layer state edges 2 message (fn [_ f] f))]
                  (mapv (fn [u f g c] (mapv + u (mapv * c (mapv - f g))))
                        state loads internal compliance)))
        mid #(get-in % [2 1])
        exact (mid displacements)
        approx (mid (nth (iterate layer (vec (repeat 3 [0.0 0.0]))) hops))]
    (report #'algo1/solve-2d-truss-fem {}
            [:fem-mm "有限元挠度 (mm)" (* -1000 exact)]
            [:mpnn-mm "图网络挠度 (mm)" (* -1000 approx)]
            [:error-pct "相对误差 (%)" (* 100 (abs (- 1.0 (/ approx exact))))]
            [:axial-kn "斜杆轴力 (kN)" (* 0.001 (peek axial-forces))])))

(def ^:private reference-gpa (get-in (gmp/load-bundle) [:tensile_q235_3d :youngs_modulus_gpa]))

(defn- inverse [[damage weight noise] _]
  (let [target (* reference-gpa (- 1.0 damage))
        observations (mapv (fn [x] [x (/ (* x (+ 1.0 (* noise (Math/sin (* 9.0 x))))) target)])
                           [0.2 0.4 0.6 0.8 1.0])
        ;; With zero physics weight the modulus stays at its initial value.
        fit (when (pos? weight)
              (algo1/inverse-identify-E observations
                                        {:force 1.0 :area 1.0 :initial-E reference-gpa
                                         :learning-rate (* 0.4 weight) :max-iter 12}))
        estimate (:E fit reference-gpa)
        mse (or (:mse fit) (mean (map (fn [[x y]] (sq (- y (/ x estimate)))) observations)))
        residual (algo1/pinn-bar-residual #(/ (* % (- 1.0 %)) (* 2.0 target))
                                          0.5 estimate 1.0 1.0 0.01)]
    (report (if fit #'algo1/inverse-identify-E #'algo1/pinn-bar-residual) {}
            [:modulus-gpa "反演模量 (GPa)" estimate]
            [:damage-pct "识别损伤 (%)" (* 100 (- 1.0 (/ estimate reference-gpa)))]
            [:mse "观测均方误差" mse]
            [:physics-loss "加权物理损失" (* weight (sq residual))])))

(defn- reliability [[sensors cv load] _]
  (let [rows (mapv (fn [row] (mapv #(/ % 0.05) row))
                   [[0.25 0.7] [0.55 1.0] [0.85 0.55] [1.0 -0.25] [0.8 -0.85] [0.45 -1.0]])
        {:keys [selected]} (algo1/efi-sensor-placement rows sensors)
        {:keys [determinant eigenvalues]} (algo1/fisher-d-optimality (mapv rows selected))
        {:keys [beta pf]} (algo1/form-reliability (fn [[r s]] (- r s)) [30.0 load] [(* 0.3 cv) 2.0])]
    (report #'algo1/efi-sensor-placement {:selected selected}
            [:determinant "信息行列式" determinant]
            [:min-eigenvalue "最小特征值" (first eigenvalues)]
            [:beta "可靠指标" beta]
            [:pf "失效概率" pf])))

;; Topic 2

(defn- pde [[n kind depth] {:keys [t]}]
  (let [dx (/ 1.0 n)
        source #(* Math/PI Math/PI (sine %))
        initial (mapv #(sine (* dx %)) (range (inc n)))
        ;; Use the exact preceding time level for a one-step stencil comparison.
        dt (* 0.4 dx dx)
        amplitude (case (int kind) 0 (constantly 1.0)
                        1 #(Math/exp (* -0.1 Math/PI Math/PI %))
                        2 #(Math/cos (* Math/PI %)))
        field (fn [s] (mapv #(* (amplitude s) %) initial))
        [primary solution reference]
        (case (int kind)
          0 [#'algo2/solve-poisson-fem-1d (algo2/solve-poisson-fem-1d n source) initial]
          1 [#'algo2/heat-parabolic-step (algo2/heat-parabolic-step (field t) 0.1 dx dt)
             (field (+ t dt))]
          2 [#'algo2/wave-hyperbolic-step
             (algo2/wave-hyperbolic-step (field (- t dt)) (field t) 1.0 dx dt)
             (field (+ t dt))])
        layers (vec (repeat (inc depth) {:weights [[1.0]] :bias [0.0]}))
        trial #(first (algo2/mlp-tanh-forward layers [(sine %)]))
        ;; All three separated solutions have the same spatial eigenproblem.
        residual (algo2/pinn-1d-residual trial source 0.5 dx)]
    (report primary {}
            [:max-u "节点最大值" (reduce max solution)]
            [:error "最大节点误差" (reduce max (map #(abs (- %1 %2)) solution reference))]
            [:fdm "泊松差分峰值" (reduce max (algo2/solve-poisson-fdm n source))]
            [:residual "空间试探残差" residual])))

(defn- burgers [[nu points noise] {:keys [t]}]
  (let [dx (/ 2.0 (inc points))
        dt (/ 0.4 (+ (/ 1.0 dx) (/ (* 2.0 nu) (sq dx))))
        ;; Sample a traveling front, then infer viscosity from noisy snapshots.
        front (fn [x] (- 0.25 (* 0.5 (Math/tanh (/ (* 0.25 (- x (* 0.25 t))) nu)))))
        u (mapv #(front (dec (* dx %))) (range (+ points 2)))
        next-u (algo2/burgers-fd-step u nu dx dt)
        observed (mapv #(+ %1 (* noise dt (Math/sin (* 1.7 %2)))) next-u (range))
        inferred (algo2/burgers-inverse-viscosity [u observed] dx dt)
        i (inc (quot points 2))
        ux (/ (- (u (inc i)) (u (dec i))) (* 2 dx))
        uxx (/ (- (+ (u (inc i)) (u (dec i))) (* 2 (u i))) (sq dx))
        ut (/ (- (observed i) (u i)) dt)]
    (report #'algo2/burgers-inverse-viscosity {}
            [:nu "反演黏度" inferred]
            [:velocity "近中心速度" (observed i)]
            [:gradient "近中心梯度" ux]
            [:residual "中心差分残差" (algo2/burgers-pinn-residual (u i) ut ux uxx nu)])))

(defn- stress [[radius method refinement] _]
  (let [h (/ (- 0.5 radius) (* 10.0 refinement))
        hoop (fn [r] (:sigma-tt (algo2/kirsch-plate-hole-stress 100.0 radius r (/ Math/PI 2))))
        edge (hoop radius)
        near (hoop (+ radius h))
        ;; Compare mixed extrapolation, cell stress and a strong-form boundary error.
        extrapolated (- (* 2 near) (hoop (+ radius (* 2 h))))
        point {:weight (sq h) :strain [(/ near 206000.0)] :stress [near]
               :mixed-stress [extrapolated]}
        [primary peak loss]
        (case (int method)
          0 [#'algo2/mdem-mixed-loss extrapolated (algo2/mdem-mixed-loss [point] 0.0 1e-5)]
          1 [#'algo2/dem-potential-energy near (algo2/dem-potential-energy [point] 0.0)]
          2 (let [sample (hoop (+ radius (* 0.5 h)))]
              [#'algo2/kirsch-plate-hole-stress sample (sq (- sample edge))]))]
    (report primary {}
            [:stress-mpa "近孔环向应力 (MPa)" peak]
            [:kt "局部集中系数" (/ peak 100.0)]
            [:error-mpa "孔边偏差 (MPa)" (- peak edge)]
            [:loss "当前目标函数" loss])))

(defn- consolidation [[cv epsilon noise] {:keys [t]}]
  (let [solve #(algo2/terzaghi-consolidation-u 0.5 % cv 1.0 100.0)
        {:keys [u U]} (solve t)
        losses (mapv (fn [i]
                       (let [s (* t 0.25 i)
                             measured (+ (:u (solve s)) (* noise (Math/sin i)))
                             trial (* 100.0 (Math/exp (- s)))]
                         (sq (/ (- measured trial) 100.0)))) [1 2 3 4])
        weights (algo2/causal-pinn-weights losses epsilon)]
    (report #'algo2/terzaghi-consolidation-u {}
            [:pressure "中层孔压 (kPa)" u]
            [:degree-pct "平均固结度 (%)" (* 100 U)]
            [:weight "末片因果权重" (peek weights)]
            [:loss "加权观测损失" (mean (map * weights losses))])))

(defn- reaction [[feed kill diffusion] {:keys [t]}]
  (let [seed (fn [a b] (mapv (fn [i] (mapv #(if (and (< 2 i 6) (< 2 % 6)) a b)
                                            (range 9))) (range 9)))
        opts {:feed feed :kill kill :du (* 0.16 diffusion) :dv (* 0.08 diffusion) :dt 0.5}
        [u v] (nth (iterate #(algo2/gray-scott-pi-step % opts)
                            [(seed 0.5 1.0) (seed 0.25 0.0)]) (inc (int (* 24 t))))
        us (mapcat identity u)
        vs (mapcat identity v)]
    (report #'algo2/gray-scott-pi-step {}
            [:mean-u "底物均值" (mean us)]
            [:peak-v "产物峰值" (reduce max vs)]
            [:mean-v "产物均值" (mean vs)]
            [:rate "平均反应速率" (mean (map #(* %1 (sq %2)) us vs))])))

(defn- beam-basis [x] (mapv #(sine (* % x)) [1 2 3]))

(defn- operator-lab [modes _]
  (let [sensors (mapv #(beam-basis (/ % 10.0)) (range 1 10))
        samples (mapv #(reduce + (map * modes %)) sensors)
        weights (mapv (fn [k column]
                        (mapv #(/ (* 0.2 %) (Math/pow (* Math/PI k) 4)) column))
                      [1 2 3] (apply mapv vector sensors))
        network {:branch [{:weights weights :bias [0 0 0]}] :trunk []}
        deflection #(algo2/deeponet-eval network samples (beam-basis %))]
    (report #'algo2/deeponet-eval {}
            [:left "四分点挠度 (m)" (deflection 0.25)]
            [:middle "跨中挠度 (m)" (deflection 0.5)]
            [:right "四分之三点挠度 (m)" (deflection 0.75)]
            [:load "载荷均方根" (Math/sqrt (mean (map sq samples)))])))

(def ^:private gates {"H" algo2/gate-H "X" algo2/gate-X "Y" algo2/gate-Y "Z" algo2/gate-Z})

(defn- quantum [[theta phi delta] {:keys [gate-seq]}]
  (let [prepared (algo2/qubit-from-angles (Math/toRadians theta) (Math/toRadians phi))
        state (reduce #(algo2/apply-gate (gates %2) %1) prepared gate-seq)
        {:keys [p0 p1]} (algo2/born-probs state)
        bloch (algo2/bloch-coords state)]
    (report #'algo2/bloch-coords {:bloch bloch}
            [:p0 "测得零的概率" p0]
            [:p1 "测得一的概率" p1]
            [:z "布洛赫纵坐标" (peek bloch)]
            [:intensity "双缝中心光强" (sq (Math/cos (* 0.5 delta)))])))

;; Topic 3

(def ^:private concrete-data
  (let [rows (vec (for [wc [0.32 0.4 0.48 0.56 0.64] age [7 14 28 56]] [wc age]))
        ys (mapv (fn [[wc age]] (:abrams (algo3/abrams-bolomey-fc wc age))) rows)
        {:keys [x transform]} (algo3/standardize-features rows)]
    {:x x :y ys :query (transform [0.43 28])
     :svr (algo3/fit-svr-rbf x ys {:c 20.0 :gamma 0.4 :max-iter 40})}))

(defn- concrete [[alpha k model] _]
  (let [{:keys [x y query svr]} concrete-data
        penalty (/ alpha (* 2.0 (count x)))
        ridge ((:predict (algo3/fit-ridge x y penalty)) query)
        lasso ((:predict (algo3/fit-lasso-cd x y penalty)) query)
        neighbors (algo3/predict-knn x y query k)
        support (algo3/predict-svr-rbf svr query)
        primary ([#'algo3/predict-svr-rbf #'algo3/fit-ridge #'algo3/fit-lasso-cd
                  #'algo3/predict-knn] model)]
    (report primary {:svr support}
            [:prediction "所选强度预测 (MPa)" ([support ridge lasso neighbors] model)]
            [:ridge "岭回归 (MPa)" ridge]
            [:lasso "套索回归 (MPa)" lasso]
            [:knn "近邻预测 (MPa)" neighbors])))

(defn- recycled [[percent wc age] _]
  (let [r (* 0.01 percent)
        base (:abrams (algo3/abrams-bolomey-fc wc age))
        strength #(algo3/rac-strength-model base %)
        xs (mapv #(vector (* 0.1 %)) (range 11))
        ys (mapv (comp strength first) xs)
        bag (algo3/fit-bagging-ensemble xs ys {:n-trees 12})
        boost (algo3/fit-gbdt-ensemble xs ys {:n-trees 16 :learning-rate 0.2})]
    (report #'algo3/fit-gbdt-ensemble {}
            [:reference "普通混凝土 (MPa)" base]
            [:strength "再生混凝土 (MPa)" (strength r)]
            [:bagging "装袋预测 (MPa)" ((:predict bag) [r])]
            [:boosting "提升预测 (MPa)" ((:predict boost) [r])])))

;; Tune a two-neuron SonReb correction on a fixed synthetic validation set.
;; The reproducible trial history can be shared across all slider queries.
(defn- correction [gain [upv wc age]]
  (algo3/mlp-predict {:w1 [[1.0 5.0 0.0] [0.0 0.0 -1.0]] :b1 [0 0] :w2 [gain -0.8]}
                     [(- upv 4.1) (- 0.48 wc) (Math/log (/ age 28.0))]))

(def ^:private ndt-trials
  (let [validation [[[3.9 0.4 28] 0.6] [[4.5 0.46 56] 1.5] [[4.2 0.36 14] 1.55]]
        evaluate (fn [{:keys [gain] :as params}]
                   {:params params
                    :loss (mean (map (fn [[row y]] (sq (- (correction gain row) y))) validation))})
        candidates (map #(hash-map :gain (mod (* % 3.70820393) 6.0)) (range 1 233))]
    (reductions (fn [history batch]
                  (conj history (evaluate (algo3/tpe-suggest history batch))))
                (mapv evaluate [{:gain 1.0} {:gain 5.0}])
                (partition 4 candidates))))

(defn- ndt [[wc age upv trials] _]
  (let [history (nth ndt-trials (- trials 2))
        best (apply min-key :loss history)
        gain (get-in best [:params :gain])
        predict (fn [[v w a :as row]] (+ (algo3/sonreb-fc v 41.0 w a) (correction gain row)))
        row [upv wc age]
        {:keys [base-value values]} (algo3/exact-shap-values predict row [[4.1 0.48 28.0]])]
    (report #'algo3/exact-shap-values {:shap values :gain gain :best-mse (:loss best)}
            [:strength "预测强度 (MPa)" (predict row)]
            [:baseline "归因基线 (MPa)" base-value]
            [:upv-shap "波速贡献 (MPa)" (first values)]
            [:trial-mse "试验平均误差²" (mean (map :loss history))])))

(defn- radar [[depth void ambient] _]
  (let [travel (algo3/gpr-hyperbola-time 0.0 0.0 (* 0.01 depth) 0.1)
        pulse (fn [x] (Math/exp (* -0.5 (sq (/ x 0.14)))))
        trace (mapv (fn [i] (let [x (- (* 0.1 i) travel)]
                              (+ (pulse x) (* void (pulse (- x 1.2)))))) (range 90))
        peaks (algo3/conv1d-detect-peaks trace [-0.5 1.0 -0.5] 0.05)
        temps (algo3/hydration-lstm-rollout ambient 35.0 24)]
    (report #'algo3/gpr-hyperbola-time {}
            [:travel-ns "钢筋双程走时 (ns)" travel]
            [:peaks "卷积检测峰数" (count peaks)]
            [:echo "空洞回波幅值" (trace (int (Math/round (* 10.0 (+ travel 1.2)))))]
            [:temperature "一天绝热温度 (°C)" (peek temps)])))

(defn- wave [[location reduction weight] {:keys [t]}]
  (let [speed #(algo3/elastic-wave-speeds % 0.2 2400.0)
        intact (:vp (speed 34e9))
        {:keys [vp vs]} (speed (* 34e9 (- 1.0 (* 0.01 reduction))))
        ;; Test a unit-length incident wave against the local damaged material.
        field (fn [x _ s] (sine (- x (* intact s))))
        residual (algo3/wave-pinn-residual field location 0.0 (/ t intact) vp 0.001 1e-7)]
    (report #'algo3/wave-pinn-residual {}
            [:vp "缺陷纵波速 (m/s)" vp]
            [:vs "缺陷横波速 (m/s)" vs]
            [:echo-us "反射到时 (μs)" (/ (* 2e6 location) intact)]
            [:loss "加权无量纲残差²" (* weight (sq (/ residual (sq intact))))])))

;; Bounds follow the notebooks in slider order. Integer endpoint pairs denote
;; discrete selectors or counts, including integral JSON doubles.
(def ^:private labs
  {"crane_fem_mbd"             [crane [5 45] [0.5 4.0] [0.4 2.2] [2.0 10.0]]
   "ml_surrogates"             [surrogate [6 30] [0.0 3.0] [0.08 0.55] [0 3]]
   "ensemble_pgfe"             [frame [3.0 9.0] [2.5 6.0] [20 220] [0 1]]
   "thermal_pgal"              [thermal [0.2 8.0] [10 60] [0.0 1.0]]
   "shm_deep_learning"         [vibration [0 55] [0.0 0.3] [0 4]]
   "gnn_truss"                 [truss [20 260] [70 260] [1 4]]
   "fem_pinn_inverse"          [inverse [0.05 0.55] [0.0 2.0] [0.0 0.25]]
   "llm_multi_agent"           [reliability [2 6] [3.0 18.0] [16.0 32.0]]
   "pde_fdm_fem_pinn"          [pde [3 16] [0 2] [1 6]]
   "burgers_pinn"              [burgers [0.005 0.08] [20 400] [0.0 0.12]]
   "dem_mdem_stress"           [stress [0.12 0.38] [0 2] [1.0 4.0]]
   "consolidation_causal_pinn" [consolidation [0.2 2.5] [0.0 5.0] [0.0 12.0]]
   "percnn_reaction_diffusion" [reaction [0.015 0.065] [0.045 0.07] [0.6 1.4]]
   "deeponet_operator"         [operator-lab [-2.0 2.0] [-2.0 2.0] [-2.0 2.0]]
   "codex_quantum_bloch"       [quantum [0.0 180.0] [0.0 360.0] [0.0 6.28]]
   "concrete_reg_knn_svr"      [concrete [0.0 10.0] [1 20] [0 3]]
   "rac_ensemble_boosting"     [recycled [0 100] [0.3 0.65] [3 90]]
   "ndt_mlp_shap_optuna"       [ndt [0.3 0.65] [3 90] [3.2 4.9] [5 60]]
   "gpr_radar_cnn_lstm"        [radar [8 28] [0.0 1.0] [10 35]]
   "concrete_wave_pinn"        [wave [0.3 0.75] [10 75] [0.05 2.0]]})

(defn- invalid! [message]
  (throw (ex-info message {:status 400})))

(defn- slider [value [lo hi]]
  (when-not (and (finite? value) (<= lo value hi)
                 (or (double? lo) (== value (int value))))
    (invalid! "Slider value outside its domain"))
  (if (integer? lo) (int value) (double value)))

(defn compute-lab
  "Evaluate one notebook frame. Time is normalized to [0,1]."
  [{:keys [kernel params t gate-seq] :or {t 0.18}}]
  (let [start (System/nanoTime)
        [run & bounds] (labs kernel)]
    (when-not run (invalid! "Unknown kernel"))
    (when-not (and (sequential? params) (= (count bounds) (count params)))
      (invalid! "Wrong slider count"))
    (when-not (and (finite? t) (<= 0 t 1)) (invalid! "Invalid time"))
    (when-not (or (nil? gate-seq)
                  (and (sequential? gate-seq) (<= (count gate-seq) 1024) (every? gates gate-seq)))
      (invalid! "Invalid gate sequence"))
    (let [response (run (mapv slider params bounds) {:t (double t) :gate-seq gate-seq})
          preview (pr-str (:result response))
          elapsed (/ (Math/round (/ (- (System/nanoTime) start) 1e4)) 100.0)]
      (assoc response :ok true :kernel kernel :engine engine :elapsed-ms elapsed
             :edn-preview (subs preview 0 (min 600 (count preview)))))))

;; Loopback HTTP transport

(def ^:private ^String host "127.0.0.1")
(def ^:private default-port 18440)
(defonce ^:private server (atom nil))

(defn compute-url []
  (str "http://" host ":" (if-let [^HttpServer s @server]
                            (.getPort (.getAddress s)) default-port)))

(defn- read-request [^HttpExchange exchange]
  (let [bytes (.readNBytes (.getRequestBody exchange) 16385)]
    (when (> (alength bytes) 16384)
      (throw (ex-info "Request too large" {:status 413})))
    (let [data (try (json/parse-string-strict (String. bytes StandardCharsets/UTF_8))
                    (catch com.fasterxml.jackson.core.JsonProcessingException _
                      (invalid! "Invalid JSON")))]
      (when-not (map? data) (invalid! "Expected a JSON object"))
      {:kernel (data "kernel") :params (data "params") :t (data "t" 0.18)
       :gate-seq (data "gate_seq")})))

(defn- route [^HttpExchange exchange]
  (let [method (.getRequestMethod exchange)
        path (.getPath (.getRequestURI exchange))]
    (cond
      (= method "OPTIONS") [204 nil]
      (= [method path] ["GET" "/healthz"]) [200 {:ok true :engine engine :kernels (count labs)}]
      (= [method path] ["POST" "/eval-lab"]) [200 (compute-lab (read-request exchange))]
      (#{"/healthz" "/eval-lab"} path) [405 {:ok false :error "Method not allowed"}]
      :else [404 {:ok false :error "Not found"}])))

(defn- handle! [^HttpExchange exchange]
  (with-open [exchange exchange]
    (doto (.getResponseHeaders exchange)
      (.set "Access-Control-Allow-Origin" "*")
      (.set "Access-Control-Allow-Headers" "Content-Type")
      (.set "Access-Control-Allow-Methods" "GET, POST, OPTIONS")
      (.set "Content-Type" "application/json; charset=utf-8"))
    (let [[status body] (try (route exchange)
                             (catch clojure.lang.ExceptionInfo e
                               [(or (:status (ex-data e)) 400) {:ok false :error (ex-message e)}])
                             (catch Exception _
                               [500 {:ok false :error "Computation failed"}]))
          bytes (when body (.getBytes (json/generate-string body) StandardCharsets/UTF_8))]
      (.sendResponseHeaders exchange status (if bytes (alength bytes) -1))
      (when bytes (.write (.getResponseBody exchange) bytes)))))

(defn start-compute-server! [& [{:keys [port] :or {port default-port}}]]
  (locking server
    (or @server
        (let [s (HttpServer/create (InetSocketAddress. host (int port)) 0)]
          (.createContext s "/" (reify HttpHandler (handle [_ exchange] (handle! exchange))))
          (.start s)
          (reset! server s)))))

(defn stop-compute-server! []
  (locking server
    (when-let [^HttpServer s @server]
      (.stop s 0)
      (reset! server nil))))
