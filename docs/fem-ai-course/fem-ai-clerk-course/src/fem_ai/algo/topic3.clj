(ns fem-ai.algo.topic3
  "Small, deterministic teaching models. X is a sequence of feature rows, y a
  sequence of scalar responses. Fitted models expose a single-row :predict fn.")

(defn- check [ok message]
  (when-not ok (throw (IllegalArgumentException. message))))

(defn- sq [x] (* (double x) x))
(defn- mean [xs] (/ (reduce + 0.0 xs) (count xs)))
(defn- relu [x] (max 0.0 x))
(defn- zeros [n] (vec (repeat n 0.0)))

(defn- shape [rows]
  (let [p (count (first rows))]
    (check (and (pos? p) (every? #(= p (count %)) rows))
           "Expected a nonempty rectangular matrix")
    [(count rows) p]))

(defn- check-data [x y]
  (check (= (first (shape x)) (count y)) "Expected one target per row"))

(defn- dot [a b]
  (check (= (count a) (count b)) "Incompatible vector sizes")
  (reduce + 0.0 (map * a b)))

(defn- distance2 [a b]
  (check (= (count a) (count b)) "Incompatible feature counts")
  (reduce + 0.0 (map #(sq (- %1 %2)) a b)))

;; 3.1 Strength and regularized regression

(defn abrams-bolomey-fc
  "Age-adjusted strengths in MPa at water/cement ratio wc and age in days.
  Both curves pass through [wc0, f28] at 28 days."
  ([wc age] (abrams-bolomey-fc wc age 0.45 45.0))
  ([wc age wc0 f28]
   (check (and (< 0 wc 2) (< 0 wc0 2) (pos? age) (pos? f28))
          "Invalid water/cement ratio, age or reference strength")
   (let [base (* f28 (Math/exp (* 0.25 (- 1.0 (Math/sqrt (/ 28.0 age))))))]
     {:abrams (* base (Math/pow 8.0 (- wc0 wc)))
      :bolomey (* base (/ (- (/ 1.0 wc) 0.5) (- (/ 1.0 wc0) 0.5)))})))

(defn- centered [xs m] (mapv #(- % m) xs))

(defn standardize-features
  "Fit population z-scores. :transform reuses training statistics on one row.
  Constant columns use a scale of one."
  [x]
  (let [[_ p] (shape x)
        cols (apply mapv vector x)
        means (mapv mean cols)
        scales (mapv (fn [col m]
                       (let [sd (Math/sqrt (mean (map sq (centered col m))))]
                         (if (zero? sd) 1.0 sd)))
                     cols means)
        transform (fn [row]
                    (check (= p (count row)) "Unexpected feature count")
                    (mapv / (mapv - row means) scales))]
    {:means means :scales scales :transform transform :x (mapv transform x)}))

(defn- soft-threshold [z penalty]
  (* (Math/signum (double z)) (relu (- (abs z) penalty))))

(defn fit-elastic-net-cd
  "Cyclic coordinate descent for SSE/(2n) + lambda*(ratio*|w|_1 +
  (1-ratio)*|w|²/2). The intercept is unpenalized. Scale features first
  when their units differ. :tol bounds the largest coefficient change."
  ([x y lambda ratio] (fit-elastic-net-cd x y lambda ratio {}))
  ([x y lambda ratio {:keys [max-iter tol] :or {max-iter 2000 tol 1e-9}}]
   (check-data x y)
   (check (and (<= 0 lambda) (<= 0 ratio 1) (pos-int? max-iter) (pos? tol))
          "Invalid regularization or iteration settings")
   (let [cols (apply mapv vector x)
         means (mapv mean cols)
         features (mapv centered cols means)
         norms (mapv #(dot % %) features)
         target (mean y)
         l1 (* (count y) lambda ratio)
         l2 (* (count y) lambda (- 1.0 ratio))
         step (fn [[w residual change] j]
                (let [col (features j)
                      norm (norms j)
                      z (+ (dot col residual) (* norm (w j)))
                      weight (if (zero? norm) 0.0
                                 (/ (soft-threshold z l1) (+ norm l2)))
                      delta (- weight (w j))]
                  [(assoc w j weight)
                   (if (zero? delta) residual (mapv #(- %1 (* delta %2)) residual col))
                   (max change (abs delta))]))]
     (loop [w (zeros (count cols)), residual (centered y target), iteration 1]
       (let [[weights errors change] (reduce step [w residual 0.0] (range (count w)))]
         (if (or (<= change tol) (= iteration max-iter))
           (let [b (- target (dot weights means))]
             {:weights weights :intercept b :iterations iteration :converged? (<= change tol)
              :predict (fn [row] (+ b (dot weights row)))})
           (recur weights errors (inc iteration))))))))

(defn fit-lasso-cd
  "L1 regression with the same scaling and options as fit-elastic-net-cd."
  ([x y lambda] (fit-lasso-cd x y lambda {}))
  ([x y lambda opts] (fit-elastic-net-cd x y lambda 1.0 opts)))

(defn fit-ridge
  "L2 regression, minimizing (MSE + lambda*|w|²)/2. Zero lambda gives OLS."
  ([x y lambda] (fit-ridge x y lambda {}))
  ([x y lambda opts] (fit-elastic-net-cd x y lambda 0.0 opts)))

(defn predict-knn
  "Mean response of the k nearest rows in Euclidean distance."
  [x y row k]
  (check-data x y)
  (check (and (pos-int? k) (<= k (count y))) "Invalid neighbor count")
  (->> (map vector x y)
       (sort-by #(distance2 row (first %)))
       (take k) (map second) mean))

(defn regression-metrics
  "For constant observations R² is 1 for a perfect fit and 0 otherwise."
  [actual predicted]
  (check (and (seq actual) (= (count actual) (count predicted)))
         "Expected equally sized nonempty samples")
  (let [errors (mapv - actual predicted)
        mse (mean (map sq errors))
        variance (mean (map sq (centered actual (mean actual))))]
    {:r2 (if (zero? variance) (if (zero? mse) 1.0 0.0) (- 1.0 (/ mse variance)))
     :rmse (Math/sqrt mse)
     :mae (mean (map abs errors))}))

(defn- rbf [gamma a b] (Math/exp (* (- gamma) (distance2 a b))))

(defn predict-svr-rbf
  "Evaluate a fitted epsilon-SVR on a single feature row."
  [{:keys [gamma support-vectors coefficients intercept]} row]
  (+ intercept (dot coefficients (map #(rbf gamma row %) support-vectors))))

(defn- pair-delta [a b slope curvature c epsilon]
  ;; Move (a,b) by (+d,-d), preserving the zero sum of dual coefficients.
  ;; The pair objective is piecewise quadratic with kinks at -a and b.
  (let [lo (max (- (- c) a) (- b c))
        hi (min (- c a) (+ b c))
        clip #(max lo (min hi %))
        objective (fn [d]
                    (+ (* slope d) (* 0.5 curvature d d)
                       (* epsilon (+ (abs (+ a d)) (abs (- b d))))))
        roots (when (pos? curvature)
                (map #(/ (- % slope) curvature) [(- (* 2 epsilon)) 0.0 (* 2 epsilon)]))]
    (apply min-key objective (conj (mapv clip (concat [lo hi (- a) b] roots)) 0.0))))

(defn- svr-bias [coeff errors c epsilon]
  ;; Intersect KKT bounds. Interior support vectors pin the bias from both sides.
  (let [bounds (map (fn [a e]
                      (let [lower (- e epsilon) upper (+ e epsilon)]
                        (cond
                          (>= a c) [##-Inf lower]
                          (<= a (- c)) [upper ##Inf]
                          (pos? a) [lower lower]
                          (neg? a) [upper upper]
                          :else [lower upper])))
                    coeff errors)]
    (* 0.5 (+ (apply max (map first bounds)) (apply min (map second bounds))))))

(defn fit-svr-rbf
  "Train RBF epsilon-SVR by pairwise dual minimization. :c bounds each
  signed coefficient. :max-iter counts full sweeps over pairs."
  ([x y] (fit-svr-rbf x y {}))
  ([x y {:keys [c epsilon gamma tol max-iter]
         :or {c 10.0 epsilon 0.1 gamma 1.0 tol 1e-7 max-iter 200}}]
   (check-data x y)
   (check (and (pos? c) (<= 0 epsilon) (pos? gamma) (pos? tol) (pos-int? max-iter))
          "Invalid SVR parameters")
   (let [rows (vec x)
         n (count rows)
         kernel (mapv (fn [row] (mapv #(rbf gamma row %) rows)) rows)
         pairs (for [i (range n), j (range (inc i) n)] [i j])
         step (fn [[a e change :as state] [i j]]
                (let [d (pair-delta (a i) (a j) (- (e j) (e i))
                                    (* 2.0 (- 1.0 ((kernel i) j))) c epsilon)]
                  (if (zero? d)
                    state
                    [(assoc a i (+ (a i) d) j (- (a j) d))
                     (mapv #(- %1 (* d (- %2 %3))) e (kernel i) (kernel j))
                     (max change (abs d))])))]
     (loop [a (zeros n), errors (mapv double y), iteration 1]
       (let [[coeff e change] (reduce step [a errors 0.0] pairs)]
         (if (or (<= change tol) (= iteration max-iter))
           (let [support (remove #(zero? (coeff %)) (range n))
                 model {:gamma gamma :support-vectors (mapv rows support)
                        :coefficients (mapv coeff support) :intercept (svr-bias coeff e c epsilon)
                        :iterations iteration :converged? (<= change tol)}]
             (assoc model :predict (partial predict-svr-rbf model)))
           (recur coeff e (inc iteration))))))))

;; 3.2 Recycled aggregate, bootstrap trees, boosting and stacking

(defn rac-strength-model
  "Reference strength (MPa) adjusted for replacement fraction r and excess
  water absorption (mass fraction). The additional linear absorption loss
  is illustrative and vanishes for fully compensated water demand."
  ([reference r] (rac-strength-model reference r 0.0))
  ([reference r absorption]
   (check (and (pos? reference) (<= 0 r 1) (<= 0 absorption 1))
          "Expected positive strength and fractions in [0,1]")
   (* reference (+ 1.0 (* -0.26 r) (* 0.04 r r)) (- 1.0 (* r absorption)))))

(defn- best-split [samples]
  ;; Maximizing the between-group sum of squares minimizes child SSE.
  (let [n (count samples)
        total (reduce + 0.0 (map second samples))
        p (count (ffirst samples))]
    (reduce
     (fn [best j]
       (let [ordered (vec (sort-by #(nth (first %) j) samples))]
         (loop [k 1, left 0.0, best best]
           (if (= k n)
             best
             (let [[row y] (ordered (dec k))
                   a (nth row j)
                   b (nth (first (ordered k)) j)
                   sum (+ left y)
                   gain (/ (sq (- (* n sum) (* k total))) (* n k (- n k)))]
               (recur (inc k) sum
                      (if (and (< a b) (> gain (:gain best)))
                        ;; Adjacent doubles can round the midpoint up to b,
                        ;; leaving the right child empty. Keep a <= split < b.
                        (let [mid (+ (* 0.5 a) (* 0.5 b))]
                          {:gain gain :feature j
                           :threshold (if (and (<= a mid) (< mid b)) mid a)})
                        best)))))))
     {:gain 0.0} (range p))))

(defn- regression-tree [samples depth]
  (let [{:keys [feature threshold]} (when (pos? depth) (best-split samples))]
    (if (nil? feature)
      (constantly (mean (map second samples)))
      (let [left? #(<= (nth % feature) threshold)
            groups (group-by #(left? (first %)) samples)
            left (regression-tree (groups true) (dec depth))
            right (regression-tree (groups false) (dec depth))]
        (fn [row] ((if (left? row) left right) row))))))

(defn- bootstrap-indices [n seed]
  ;; Park-Miller stream, threaded as immutable values for repeatable resampling.
  (let [m 2147483647]
    (->> (iterate #(mod (* 48271 %) m) (inc (mod seed (dec m))))
         rest (map #(quot (* n %) m)))))

(defn fit-bagging-ensemble
  "Average :n-trees regression trees trained on seeded n-of-n bootstraps."
  ([x y] (fit-bagging-ensemble x y {}))
  ([x y {:keys [n-trees max-depth seed] :or {n-trees 25 max-depth 3 seed 42}}]
   (check-data x y)
   (check (and (pos-int? n-trees) (pos-int? max-depth) (integer? seed))
          "Invalid bagging parameters")
   (let [samples (mapv vector x y)
         n (count y)
         draws (take n-trees (partition n (bootstrap-indices n seed)))
         trees (mapv #(regression-tree (mapv samples %) max-depth) draws)]
     {:trees trees :predict (fn [row] (mean (map #(% row) trees)))})))

(defn fit-gbdt-ensemble
  "Squared-error boosting. Each tree fits the residual after all prior updates."
  ([x y] (fit-gbdt-ensemble x y {}))
  ([x y {:keys [n-trees max-depth learning-rate]
         :or {n-trees 30 max-depth 1 learning-rate 0.1}}]
   (check-data x y)
   (check (and (nat-int? n-trees) (pos-int? max-depth) (pos? learning-rate))
          "Invalid boosting parameters")
   (let [base (mean y)
         update-fit (fn [v tree row] (+ v (* learning-rate (tree row))))]
     (loop [trees [], fitted (vec (repeat (count y) base))]
       (if (= (count trees) n-trees)
         {:base base :trees trees :learning-rate learning-rate
          :predict (fn [row] (reduce #(update-fit %1 %2 row) base trees))}
         (let [tree (regression-tree (mapv vector x (mapv - y fitted)) max-depth)]
           (recur (conj trees tree) (mapv #(update-fit %1 tree %2) fitted x))))))))

(defn fit-stacking-meta
  "Fit ridge on out-of-fold base predictions (one column per learner).
  With base predictors supplied, :predict accepts original feature rows.
  Use a held-out calibration set when passing fitted models or functions."
  ([predictions y lambda] (fit-ridge predictions y lambda))
  ([learners x y lambda]
   (let [predictors (mapv #(if (map? %) (:predict %) %) learners)
         features (fn [row] (mapv #(% row) predictors))
         model (fit-stacking-meta (mapv features x) y lambda)]
     (assoc model :predict (comp (:predict model) features)))))

;; 3.3 Nondestructive testing, attribution and parameter search

(defn sonreb-fc
  "Illustrative combined strength in MPa. UPV is in km/s, rebound is a
  hammer index, and the optional mix and age corrections use days."
  ([upv rebound] (sonreb-fc upv rebound 0.48 28.0))
  ([upv rebound wc age]
   (check (every? pos? [upv rebound wc age]) "Expected positive SonReb inputs")
   (* 37.0 (Math/pow (/ upv 4.1) 2.45) (Math/pow (/ rebound 38.0) 1.25)
      (Math/pow (/ 0.48 wc) 0.42) (Math/pow (/ age 28.0) 0.12))))

(defn mlp-predict
  "Dense hidden layer (one row of w1 and one b1 per neuron), then a
  scalar linear output with weights w2 and bias b2."
  [{:keys [w1 b1 w2 b2 activation] :or {activation :relu b2 0.0}} row]
  (check (= (count w1) (count b1) (count w2)) "Inconsistent hidden layer")
  (let [activate (case activation :relu relu :tanh #(Math/tanh %))
        hidden (mapv #(activate (+ (dot %1 row) %2)) w1 b1)]
    (+ b2 (dot w2 hidden))))

(defn exact-shap-values
  "Exact interventional SHAP for a scalar predictor and empirical background
  rows. Absent features come from the same background row. Exponential in
  feature count, intended for small models."
  [predict x background]
  (let [[_ p] (shape background)
        _ (check (= p (count x)) "Background must match feature count")
        indices (range p)
        subsets (reduce (fn [sets i] (into sets (map #(conj % i) sets))) [#{}] indices)
        value (fn [s]
                (if (= p (count s))
                  (predict x)
                  (mean (map (fn [row]
                               (predict (reduce #(assoc %1 %2 (nth x %2)) (vec row) s)))
                             background))))
        values (zipmap subsets (map value subsets))
        ;; w(k) = k! (p-k-1)! / p!, evaluated without factorials.
        weights (vec (reductions (fn [w k] (* w (/ (double k) (- p k))))
                                 (/ 1.0 p) (range 1 p)))
        phi (fn [i]
              (reduce + 0.0
                      (for [s subsets :when (not (contains? s i))]
                        (* (weights (count s)) (- (values (conj s i)) (values s))))))]
    {:base-value (values #{}) :values (mapv phi indices)}))

(defn- parzen-density [samples lo hi]
  ;; One broad uniform prior keeps both densities positive in sparse branches.
  (let [width (- hi lo)
        n (count samples)
        sd (if (pos? n) (Math/sqrt (mean (map sq (centered samples (mean samples))))) 0.0)
        h (max (/ width 100.0) (* 1.06 sd (Math/pow (max 1 n) -0.2)))
        norm (* h (Math/sqrt (* 2.0 Math/PI)))]
    (fn [x]
      (/ (+ (/ 1.0 width)
            (/ (reduce + 0.0 (map #(Math/exp (* -0.5 (sq (/ (- x %) h)))) samples))
               norm))
         (inc n)))))

(defn tpe-suggest
  "Minimize :loss over trials {:params {...} :loss number}. Rank supplied
  numeric parameter maps by the product of good/bad Parzen density ratios.
  Omit inactive parameters in conditional branches. Bounds are inferred
  from trials and candidates. Returns the winning parameter map."
  ([trials candidates] (tpe-suggest trials candidates 0.25))
  ([trials candidates good-fraction]
   (check (and (>= (count trials) 2) (seq candidates) (< 0 good-fraction 1))
          "TPE needs two trials, candidates and a fraction in (0,1)")
   (let [n (count trials)
         cut (min (dec n) (int (Math/ceil (* n good-fraction))))
         [good bad] (split-at cut (map :params (sort-by :loss trials)))
         params (concat good bad candidates)
         log-ratio (fn [k]
                     (let [xs (keep #(get % k) params)
                           lo (apply min xs)
                           hi (apply max xs)]
                       (if (== lo hi)
                         (constantly 0.0)
                         (let [density (fn [group] (parzen-density (keep #(get % k) group) lo hi))
                               l (density good)
                               g (density bad)]
                           (fn [v] (- (Math/log (l v)) (Math/log (g v))))))))
         ks (set (mapcat keys candidates))
         scores (zipmap ks (map log-ratio ks))
         score (fn [candidate] (reduce-kv #(+ %1 ((scores %2) %3)) 0.0 candidate))]
     (apply max-key score candidates))))

;; 3.4 Radar, image filters and hydration

(defn gpr-hyperbola-time
  "Two-way travel time. Use m and m/ns for ns, or m and m/s for seconds."
  [x x0 depth velocity]
  (check (and (<= 0 depth) (pos? velocity)) "Invalid depth or velocity")
  (* (/ 2.0 velocity) (Math/hypot depth (- x x0))))

(defn conv1d-detect-peaks
  "Valid CNN cross-correlation followed by ReLU and local maximum detection.
  Returns input center indices (right center for even kernels). Selects the
  first sample of a plateau, strictly above threshold."
  ([signal kernel] (conv1d-detect-peaks signal kernel 0.0))
  ([signal kernel threshold]
   (let [k (count kernel)]
     (check (and (<= 1 k (count signal)) (<= 0 threshold)) "Invalid filter or threshold")
     (let [a (mapv #(relu (dot kernel %)) (partition k 1 signal))]
       (vec (for [i (range (count a))
                  :let [v (a i)]
                  :when (and (> v threshold) (> v (get a (dec i) 0.0))
                             (>= v (get a (inc i) 0.0)))]
              (+ i (quot k 2))))))))

(defn conv2d-valid
  "Stride-one CNN cross-correlation without padding, bias or activation."
  [image kernel]
  (let [[h w] (shape image)
        [kh kw] (shape kernel)
        rows (mapv vec image)]
    (check (and (<= kh h) (<= kw w)) "Kernel exceeds image")
    (mapv (fn [window]
            (mapv (fn [j]
                    (reduce + 0.0 (map #(dot %1 (subvec %2 j (+ j kw))) kernel window)))
                  (range (inc (- w kw)))))
          (partition kh 1 rows))))

(defn grad-cam-2d
  "ReLU of the channel-weighted activation sum. Supply one spatial gradient
  map per channel (globally averaged here) or already averaged scalar weights."
  [activations gradients]
  (check (and (seq activations) (= (count activations) (count gradients)))
         "Expected one gradient per channel")
  (let [dims (shape (first activations))
        weights (mapv (fn [g]
                        (if (number? g) g
                            (do (check (= dims (shape g)) "Gradient shape mismatch")
                                (mean (mapcat identity g)))))
                      gradients)]
    (check (every? #(= dims (shape %)) activations) "Activation shape mismatch")
    (mapv (fn [rows] (mapv #(relu (dot weights %)) (apply mapv vector rows)))
          (apply mapv vector activations))))

(defn- sigmoid [x] (/ 1.0 (+ 1.0 (Math/exp (- x)))))

(defn hydration-lstm-rollout
  "Adiabatic temperatures including the initial value (°C). A scalar LSTM
  takes the remaining heat fraction as input. Each gate is [input recurrent
  bias]. The hidden state modulates the log hydration rate around 1/tau.
  Time step dt and tau are in hours. Default weights are illustrative."
  ([initial rise steps] (hydration-lstm-rollout initial rise steps {}))
  ([initial rise steps {:keys [dt tau forget input candidate output readout]
                        :or {dt 1.0 tau 24.0 forget [0.4 0.2 1.0]
                             input [1.0 0.1 -0.4] candidate [1.2 0.2 0.0]
                             output [0.5 0.3 0.1] readout 0.6}}]
   (check (and (nat-int? steps) (<= 0 rise) (pos? dt) (pos? tau))
          "Invalid hydration time or temperature rise")
   (loop [temps [(double initial)], h 0.0, cell 0.0, remaining 1.0]
     (if (> (count temps) steps)
       temps
       (let [state [remaining h 1.0]
             gate #(sigmoid (dot % state))
             c (+ (* (gate forget) cell)
                  (* (gate input) (Math/tanh (dot candidate state))))
             hidden (* (gate output) (Math/tanh c))
             rate (/ (Math/exp (* readout hidden)) tau)
             unreacted (* remaining (Math/exp (* (- dt) rate)))]
         (recur (conj temps (+ initial (* rise (- 1.0 unreacted))))
                hidden c unreacted))))))

;; 3.5 Isotropic wave mechanics

(defn elastic-wave-speeds
  "Bulk P- and S-wave speeds in m/s for Young's modulus in Pa, Poisson
  ratio nu and density in kg/m³."
  [youngs nu rho]
  (check (and (pos? youngs) (< -1.0 nu 0.5) (pos? rho))
         "Invalid isotropic elastic properties")
  (let [specific (/ (double youngs) (* rho (+ 1.0 nu)))]
    {:vp (Math/sqrt (* specific (/ (- 1.0 nu) (- 1.0 (* 2.0 nu)))))
     :vs (Math/sqrt (* 0.5 specific))}))

(defn fdtd-wave-2d-step
  "One centered time step of u_tt = c² Δu on a square grid. Velocity is
  a scalar or a grid. Zero-speed cells model pressure-release voids.
  The outer boundary and voids are held at zero. dt is in seconds, dx in m."
  [previous current velocity dt dx]
  (let [[h w :as dims] (shape current)
        field? (not (number? velocity))
        speeds (if field? (mapcat identity velocity) [velocity])]
    (check (and (>= h 3) (>= w 3) (= dims (shape previous))
                (or (not field?) (= dims (shape velocity))))
           "Expected matching grids of at least 3 by 3")
    (check (and (pos? dt) (pos? dx) (every? #(<= 0 %) speeds)
                (<= (* (apply max speeds) dt (Math/sqrt 2.0)) dx))
           "Invalid speed, spacing or unstable 2D Courant number")
    (let [speed (if field? (mapv vec velocity) velocity)
          prev (mapv vec previous)
          curr (mapv vec current)
          ratio (/ (double dt) dx)
          c (fn [i j] (if field? ((speed i) j) speed))
          active? (fn [i j] (and (< 0 i (dec h)) (< 0 j (dec w)) (pos? (c i j))))
          u (fn [i j] (if (active? i j) ((curr i) j) 0.0))
          step (fn [i j]
                 (if (active? i j)
                   (let [v ((curr i) j)
                         lap (+ (u (dec i) j) (u (inc i) j)
                                (u i (dec j)) (u i (inc j)) (* -4.0 v))]
                     (+ (- (* 2.0 v) ((prev i) j)) (* (sq (* (c i j) ratio)) lap)))
                   0.0))]
      (mapv (fn [i] (mapv #(step i %) (range w))) (range h)))))

(defn wave-pinn-residual
  "Absolute residual from analytic second derivatives, or a scalar predictor
  u(x,y,t) evaluated with centered differences using spatial and time steps."
  ([u-tt u-xx u-yy c]
   (abs (- u-tt (* (sq c) (+ u-xx u-yy)))))
  ([u x y t c dx dt]
   (check (and (pos? dx) (pos? dt)) "Expected positive step sizes")
   (let [center (u x y t)
         d2 (fn [a b step] (/ (- (+ a b) (* 2.0 center)) (sq step)))]
     (wave-pinn-residual
      (d2 (u x y (+ t dt)) (u x y (- t dt)) dt)
      (d2 (u (+ x dx) y t) (u (- x dx) y t) dx)
      (d2 (u x (+ y dx) t) (u x (- y dx) t) dx)
      c))))
