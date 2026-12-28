(ns fem-ai.algo.topic1
  "Small dense teaching models. Use consistent SI units, radians, zero-based
  indices and row-major vectors. Regression fits expose a scalar :predict
  function accepting one feature vector, except for the explicit GP predictor.")

(defn- check [condition message]
  (when-not condition (throw (IllegalArgumentException. message))))

(defn- sq [x] (* (double x) x))
(defn- mean [xs] (/ (reduce + 0.0 xs) (count xs)))
(defn- zeros [n] (vec (repeat n 0.0)))
(defn- transpose [a] (apply mapv vector a))
(defn- dot [x y]
  (check (= (count x) (count y)) "Vector dimensions differ.")
  (reduce + 0.0 (map #(* (double %1) %2) x y)))
(defn- norm [v] (Math/sqrt (dot v v)))
(defn- distance2 [a b]
  (check (= (count a) (count b)) "Point dimensions differ.")
  (reduce + 0.0 (map #(sq (- (double %1) %2)) a b)))
(defn- axpy [x a y] (mapv #(+ %1 (* a %2)) x y))
(defn- mv [a x] (mapv #(dot % x) a))
(defn- gram [columns] (mapv #(mv columns %) columns))

(defn- rectangular? [a]
  (and (seq a) (seq (first a)) (apply = (map count a))))

(defn- training! [xs ys]
  (check (and (rectangular? xs) (= (count xs) (count ys)))
         "Expected a nonempty rectangular design and one target per row."))

(defn- triangular-solve [a b lower?]
  (let [indices (range (count b))]
    (reduce (fn [x i]
              (let [row (a i)]
                (assoc x i (/ (- (b i) (dot row x)) (row i)))))
            (zeros (count b)) (if lower? indices (reverse indices)))))

(defn- cholesky [a]
  (reduce
   (fn [l i]
     (conj l
           (reduce (fn [row j]
                     (let [diagonal? (= i j)
                           v (- (get-in a [i j]) (dot row (if diagonal? row (l j))))]
                       (when diagonal?
                         (check (pos? v) "Expected a positive definite matrix."))
                       (assoc row j (if diagonal? (Math/sqrt v) (/ v (get-in l [j j]))))))
                   (zeros (count a)) (range (inc i)))))
   [] (range (count a))))

;; 1.1  Lateral bending mode with a moving pendulum pivot

(defn- rk4 [f t y h]
  (let [half (* 0.5 h)
        a (f t y)
        b (f (+ t half) (axpy y half a))
        c (f (+ t half) (axpy y half b))
        d (f (+ t h) (axpy y h c))]
    (axpy y (/ h 6.0) (mapv #(+ %1 (* 2.0 (+ %2 %3)) %4) a b c d))))

(defn simulate-crane-mbd
  "Tip-normalized cantilever mode with stiffness 3 EI / height³. :force is
  a horizontal force function of time. :initial is [tip velocity angle rate],
  angle measured from downward vertical. Base moment is elastic (k tip height).
  Peaks are absolute values over the sampled trajectory, including both ends."
  [{:keys [height EI modal-mass load-mass rope-length damping gravity
           initial force dt duration]
    :or {height 10.0 EI 1e7 modal-mass 1000.0 load-mass 200.0 rope-length 4.0
         damping 100.0 gravity 9.81 initial [0.0 0.0 0.0 0.0]
         force (constantly 0.0) dt 0.01 duration 10.0}}]
  (check (and (every? pos? [height EI modal-mass rope-length gravity dt])
              (every? #(>= % 0) [duration load-mass damping]) (= 4 (count initial)))
         "Invalid crane parameters or initial state.")
  (let [k (/ (* 3.0 EI) (* height (sq height)))
        ;; Eliminate angular acceleration from the two coupled mass equations.
        derivative (fn [t [q v theta omega]]
                     (let [s (Math/sin theta)
                           c (Math/cos theta)
                           tension-term (+ (* rope-length (sq omega)) (* gravity c))
                           a (/ (+ (- (force t) (* damping v) (* k q))
                                   (* load-mass s tension-term))
                                (+ modal-mass (* load-mass s s)))]
                       [v a omega (/ (- (+ (* gravity s) (* a c))) rope-length)]))
        sample (fn [t [q v theta omega]]
                 {:time t :tip-deflection q :velocity v :swing-angle theta
                  :angular-velocity omega :base-moment (* height k q)})
        trajectory (loop [i 0 t 0.0 state initial path []]
                     (let [path (conj path (sample t state))]
                       (if (>= t duration)
                         path
                         (let [end (min (double duration) (* (inc i) (double dt)))]
                           (recur (inc i) end (rk4 derivative t state (- end t)) path)))))
        peak (fn [key] (reduce max (map #(abs (key %)) trajectory)))]
    {:trajectory trajectory :peak-tip-deflection (peak :tip-deflection)
     :peak-swing-angle (peak :swing-angle) :peak-base-moment (peak :base-moment)}))

;; 1.2  Regression

(defn- least-squares [a b]
  ;; Givens QR on the augmented matrix [A | b] avoids squaring the condition number.
  (let [p (count (first a))
        n (count a)]
    (check (>= n p) "Underdetermined regression.")
    (loop [j 0 rows (mapv conj a b)]
      (if (= j p)
        (triangular-solve (mapv #(subvec % 0 p) (take p rows))
                          (mapv peek (take p rows)) false)
        (let [rotate (fn [matrix i]
                       (let [u (matrix j) v (matrix i)
                             r (Math/hypot (u j) (v j))]
                         (if (zero? r)
                           matrix
                           (let [c (/ (u j) r) s (/ (v j) r)]
                             (assoc matrix
                                    j (mapv #(+ (* c %1) (* s %2)) u v)
                                    i (mapv #(- (* c %2) (* s %1)) u v))))))
              next-rows (reduce rotate rows (range (inc j) n))
              scale (norm (mapv #(nth % j) a))]
          (check (> (abs (get-in next-rows [j j])) (* 1e-13 scale))
                 "Rank-deficient design. Use positive ridge regularization.")
          (recur (inc j) next-rows))))))

(defn fit-ridge
  "Minimize SSE + lambda ||weights||² with an unpenalized intercept."
  [xs ys lambda]
  (training! xs ys)
  (check (>= lambda 0) "Negative penalty.")
  (let [p (count (first xs))
        penalty (when (pos? lambda)
                  (mapv #(assoc (zeros (inc p)) (inc %) (Math/sqrt lambda)) (range p)))
        beta (least-squares (into (mapv #(into [1.0] %) xs) penalty)
                            (into (vec ys) (zeros (count penalty))))
        weights (subvec beta 1)]
    {:intercept (beta 0) :weights weights
     :predict (fn [x] (+ (beta 0) (dot weights x)))}))

(defn fit-ols
  "Ordinary least squares with an intercept. Requires full column rank."
  [xs ys]
  (fit-ridge xs ys 0.0))

(defn predict-knn
  "Average the k nearest responses in Euclidean distance. Ties keep input order."
  [xs ys x k]
  (training! xs ys)
  (check (and (pos-int? k) (<= k (count xs))) "Invalid neighbor count.")
  (mean (map second (take k (sort-by first (map #(vector (distance2 x %1) %2) xs ys))))))

(defn- rbf [{:keys [length-scale variance] :or {length-scale 1.0 variance 1.0}}]
  (check (every? pos? [length-scale variance]) "Invalid RBF parameters.")
  (fn [a b] (* variance (Math/exp (/ (distance2 a b) (* -2.0 (sq length-scale)))))))

(defn- kernel-row [kernel xs x] (mapv #(kernel x %) xs))

(defn fit-gpr-rbf
  "Zero-mean GP. Options are :length-scale, signal :variance, and observation
  noise standard deviation :sigma. A positive sigma permits repeated inputs."
  ([xs ys] (fit-gpr-rbf xs ys {}))
  ([xs ys {:keys [sigma] :or {sigma 1e-6} :as opts}]
   (training! xs ys)
   (check (>= sigma 0) "Negative noise standard deviation.")
   (let [kernel (rbf opts)
         k (mapv #(update (kernel-row kernel xs %2) %1 + (sq sigma)) (range) xs)
         l (cholesky k)
         alpha (triangular-solve (transpose l) (triangular-solve l (vec ys) true) false)]
     {:xs xs :kernel kernel :L l :alpha alpha})))

(defn predict-gpr-rbf
  "Posterior mean and latent function standard deviation at one input."
  [{:keys [xs kernel L alpha]} x]
  (let [k (kernel-row kernel xs x)
        v (triangular-solve L k true)]
    {:mean (dot k alpha) :std (Math/sqrt (max 0.0 (- (kernel x x) (dot v v))))}))

(defn- svr-pair [k limit epsilon [alpha residual] [i j]]
  ;; Move along e_i - e_j, preserving sum(alpha)=0. The two absolute
  ;; values change slope at -a and b. Minimize on each smooth interval.
  (let [a (alpha i) b (alpha j)
        lo (max (- (- limit) a) (- b limit))
        hi (min (- limit a) (+ b limit))
        slope (- (residual j) (residual i))
        curvature (- (+ (get-in k [i i]) (get-in k [j j])) (* 2.0 (get-in k [i j])))
        cost (fn [d] (+ (* slope d) (* 0.5 curvature (sq d))
                        (* epsilon (+ (abs (+ a d)) (abs (- b d))))))
        candidates (concat [lo hi (- a) b]
                           (when (pos? curvature)
                             (map #(/ (- (* % epsilon) slope) curvature) [-2 0 2])))
        d (reduce (fn [best x] (if (and (<= lo x hi) (< (cost x) (cost best))) x best))
                  0.0 candidates)]
    (if (zero? d)
      [alpha residual]
      [(assoc alpha i (+ a d) j (- b d))
       (axpy residual d (mapv - (k j) (k i)))])))

(defn fit-svr-rbf
  "Epsilon-SVR with a free intercept. Cyclic exact pair updates solve the
  box-constrained dual. :C bounds each signed coefficient, :tol bounds change
  per sweep. RBF options match fit-gpr-rbf."
  ([xs ys] (fit-svr-rbf xs ys {}))
  ([xs ys {:keys [C epsilon tol max-iter] :or {C 1.0 epsilon 0.1 tol 1e-8 max-iter 200}
           :as opts}]
   (training! xs ys)
   (check (and (pos? C) (>= epsilon 0) (pos? tol) (pos-int? max-iter)) "Invalid SVR options.")
   (let [kernel (rbf opts)
         k (mapv #(kernel-row kernel xs %) xs)
         n (count xs)
         pairs (for [i (range n) j (range i)] [i j])]
     (loop [step 1 state [(zeros n) (vec ys)]]
       (let [[alpha residual :as next-state] (reduce (partial svr-pair k C epsilon) state pairs)
             done? (< (norm (mapv - alpha (first state))) tol)]
         (if (or done? (= step max-iter))
           ;; For fixed coefficients, any median of the 2n tube endpoints
           ;; minimizes the primal loss with respect to the intercept.
           (let [ends (vec (sort (mapcat #(vector (- % epsilon) (+ % epsilon)) residual)))
                 bias (* 0.5 (+ (ends (dec n)) (ends n)))]
             {:alpha alpha :intercept bias :iterations step :converged? done?
              :predict (fn [x] (+ bias (dot alpha (kernel-row kernel xs x))))})
           (recur (inc step) next-state)))))))

(defn- split-candidates [xs ys j]
  (let [rows (vec (sort-by first (map #(vector (nth %1 j) %2) xs ys)))
        sums (vec (reductions + 0.0 (map second rows)))
        n (count ys)
        total (peek sums)]
    (for [i (range 1 n)
          :let [x (first (rows (dec i))) z (first (rows i))]
          :when (< x z)
          :let [s (sums i)
                left (/ s i) right (/ (- total s) (- n i))]]
      {:feature j :threshold (* 0.5 (+ x z)) :left left :right right
       :gain (* (/ (* i (- n i)) (double n)) (sq (- left right)))})))

(defn fit-decision-stump
  "Least-squares regression stump. Optionally restrict candidate feature indices."
  ([xs ys] (fit-decision-stump xs ys (range (count (first xs)))))
  ([xs ys features]
   (training! xs ys)
   (let [baseline {:gain 0.0 :left (mean ys) :right (mean ys)}
         {:keys [feature threshold left right] :as split}
         (reduce #(if (> (:gain %2) (:gain %1)) %2 %1) baseline
                 (mapcat #(split-candidates xs ys %) features))]
     (assoc split :predict
            (fn [x]
              (check (= (count x) (count (first xs))) "Feature dimensions differ.")
              (if (and feature (> (nth x feature) threshold)) right left))))))

;; 1.3  Ensembles and physics-guided frame features

(defn fit-rf-stumps
  "Bootstrap regression stumps using :mtry random columns without replacement
  per tree. A local, immutable Park-Miller sequence makes fits reproducible."
  ([xs ys] (fit-rf-stumps xs ys {}))
  ([xs ys {:keys [n-trees mtry seed] :or {n-trees 64 seed 1}}]
   (training! xs ys)
   (let [xs (vec xs) ys (vec ys)
         p (count (first xs)) n (count xs)
         m (or mtry (max 1 (int (Math/sqrt p))))
         randoms (rest (iterate #(mod (* 48271 %) 2147483647)
                                (inc (mod seed 2147483646))))
         tree (fn [draws]
                (let [sample (mapv #(int (* n (/ % 2147483647.0))) (take n draws))
                      keys-by-col (vec (drop n draws))
                      features (take m (sort-by keys-by-col (range p)))]
                  (fit-decision-stump (mapv xs sample) (mapv ys sample) features)))]
     (check (and (pos-int? n-trees) (pos-int? m) (<= m p)) "Invalid forest size or mtry.")
     (let [trees (mapv tree (take n-trees (partition (+ n p) randoms)))]
       {:trees trees :predict (fn [x] (mean (map #((:predict %) x) trees)))}))))

(defn fit-gbdt
  "Squared-error boosting with residual stumps and shrinkage."
  ([xs ys] (fit-gbdt xs ys {}))
  ([xs ys {:keys [n-trees learning-rate] :or {n-trees 50 learning-rate 0.1}}]
   (training! xs ys)
   (check (and (nat-int? n-trees) (< 0 learning-rate 2)) "Invalid boosting parameters.")
   (let [base (mean ys)]
     (loop [trees [] residual (mapv #(- % base) ys)]
       (if (= n-trees (count trees))
         {:intercept base :trees trees
          :predict (fn [x] (+ base (* learning-rate (reduce + (map #((:predict %) x) trees)))))}
         (let [tree (fit-decision-stump xs residual)]
           (recur (conj trees tree)
                  (axpy residual (- learning-rate) (mapv (:predict tree) xs)))))))))

(defn fit-stacking
  "Train a ridge combiner on out-of-fold predictions, then refit each base
  learner on all rows. Each :learners entry takes [xs ys] and returns a fit."
  ([xs ys] (fit-stacking xs ys {}))
  ([xs ys {:keys [learners folds lambda]
           :or {learners [fit-decision-stump #(fit-ridge %1 %2 1e-4) fit-gbdt]
                lambda 1e-6}}]
   (training! xs ys)
   (let [n (count xs) xs (vec xs) ys (vec ys)
         k (or folds (min n 5))
         train (fn [x y] (mapv #(:predict (% x y)) learners))
         forecast (fn [models x] (mapv #(% x) models))]
     (check (and (seq learners) (pos-int? k) (<= 2 k n)) "Invalid learners or fold count.")
     (let [holdout (fn [rows fold]
                     (let [test-ids (range fold n k)
                           ids (remove (set test-ids) (range n))
                           models (train (mapv xs ids) (mapv ys ids))]
                       (reduce #(assoc %1 %2 (forecast models (xs %2))) rows test-ids)))
           oof (reduce holdout (vec (repeat n nil)) (range k))
           combiner (fit-ridge oof ys lambda)
           models (train xs ys)]
       {:combiner combiner :out-of-fold oof
        :predict (fn [x] ((:predict combiner) (forecast models x)))}))))

(defn pgfe-features
  "Append generalized internal forces K u and imbalance K u - f to each
  frame's displacement vector. Use consistently scaled, free DOFs only."
  [k u f]
  (check (and (rectangular? k) (= (count k) (count (first k)) (count u) (count f)))
         "Incompatible equilibrium dimensions.")
  (let [internal (mv k u)]
    (into (into (vec u) internal) (map - internal f))))

(defn pgfe-equilibrium-loss
  "Displacement MSE plus lambda times mean squared force imbalance."
  [k u f observed lambda]
  (check (and (>= lambda 0) (= (count u) (count observed))) "Invalid loss inputs.")
  (let [n (count u)
        residual (subvec (pgfe-features k u f) (* 2 n))]
    (+ (/ (distance2 u observed) n) (* lambda (mean (map sq residual))))))

;; 1.4  Steady heat transport and physics-guided active learning

(defn solve-2d-thermal-field
  "Solve -diffusivity ΔT + velocity · grad T = source on a rectangle.
  :nx and :ny count nodes including edges. :boundary and :source are (x,y)
  functions. Rows run from y=0 upward. Uses upwind advection and in-place
  sweep ordering (SOR), stopping on maximum nodal change."
  [{:keys [nx ny width height diffusivity velocity boundary source omega tol max-iter]
    :or {nx 21 ny 21 width 1.0 height 1.0 diffusivity 1.0 velocity [0.0 0.0]
         boundary (fn [_ _] 0.0) source (fn [_ _] 0.0)
         omega 1.5 tol 1e-8 max-iter 10000}}]
  (check (and (every? #(and (pos-int? %) (>= % 3)) [nx ny])
              (every? pos? [width height diffusivity tol]) (< 0 omega 2)
              (= 2 (count velocity)) (pos-int? max-iter)) "Invalid thermal solver options.")
  (let [dx (/ (double width) (dec nx)) dy (/ (double height) (dec ny))
        [vx vy] velocity
        weight (fn [h v] (+ (/ diffusivity (sq h)) (/ (max 0.0 v) h)))
        w (weight dx vx) e (weight dx (- vx))
        s (weight dy vy) n (weight dy (- vy))
        diagonal (+ w e s n)
        grid (mapv (fn [j]
                     (mapv (fn [i]
                             (if (or (zero? i) (zero? j) (= i (dec nx)) (= j (dec ny)))
                               (double (boundary (* dx i) (* dy j))) 0.0))
                           (range nx)))
                   (range ny))
        cells (for [j (range 1 (dec ny)) i (range 1 (dec nx))]
                [j i (source (* dx i) (* dy j))])
        relax (fn [[g error] [j i q]]
                (let [row (g j) old (row i)
                      rhs (+ q (* w (row (dec i))) (* e (row (inc i)))
                             (* s ((g (dec j)) i)) (* n ((g (inc j)) i)))
                      change (* omega (- (/ rhs diagonal) old))]
                  [(assoc g j (assoc row i (+ old change))) (max error (abs change))]))]
    (loop [step 1 g grid]
      (let [[next-grid error] (reduce relax [g 0.0] cells)]
        (if (or (< error tol) (= step max-iter))
          {:grid next-grid :iterations step :max-change error :converged? (< error tol)}
          (recur (inc step) next-grid))))))

(defn pgal-acquisition
  "Weighted sum of predictive std, spatial gradient norm and distance to
  the nearest sampled location. Supply weights in that order to scale units."
  ([x std gradient samples] (pgal-acquisition x std gradient samples [1.0 1.0 1.0]))
  ([x std gradient samples weights]
   (check (and (seq samples) (>= std 0) (= 3 (count weights))
               (every? #(= (count x) (count %)) (conj (seq samples) gradient)))
          "Invalid acquisition inputs.")
   (dot weights [std (norm gradient) (Math/sqrt (reduce min (map #(distance2 x %) samples)))])))

;; 1.5  Vibration features and recurrent cells

(defn cantilever-modal-freqs
  "Euler-Bernoulli bending frequencies in Hz for a uniform clamped-free
  beam. Newton iteration solves cos(z) + sech(z) = 0 for each mode."
  [E I density area length modes]
  (check (and (pos-int? modes) (every? pos? [E I density area length])) "Invalid beam.")
  (let [scale (/ (Math/sqrt (/ (* (double E) I) (* (double density) area)))
                 (* 2.0 Math/PI (sq length)))
        newton (fn [z]
                 (let [sech (/ 1.0 (Math/cosh z))]
                   (+ z (/ (+ (Math/cos z) sech)
                           (+ (Math/sin z) (* sech (Math/tanh z)))))))]
    (mapv (fn [i] (* scale (sq (nth (iterate newton (* Math/PI (+ i 0.5))) 6))))
          (range modes))))

(defn dft-magnitude-spectrum
  "One-sided amplitude spectrum of real samples, including DC. Bin k is
  k * sample-rate / N Hz. DC and the even-length Nyquist bin are undoubled."
  [samples]
  (check (seq samples) "Empty signal.")
  (let [n (count samples)]
    (mapv (fn [k]
            (let [step (/ (* 2.0 Math/PI k) n)
                  project (fn [f] (reduce + (map #(* %1 (f (* step %2))) samples (range))))
                  amplitude (Math/hypot (project #(Math/cos %)) (project #(Math/sin %)))]
              (* (/ amplitude n) (if (or (zero? k) (= (* 2 k) n)) 1.0 2.0))))
          (range (inc (quot n 2))))))

(defn conv1d-relu
  "Single-channel valid cross-correlation (deep learning convention), stride 1."
  [signal kernel bias]
  (check (and (seq kernel) (<= (count kernel) (count signal))) "Invalid kernel width.")
  (mapv #(max 0.0 (+ bias (dot % kernel))) (partition (count kernel) 1 signal)))

(defn- sigmoid [x] (/ 1.0 (+ 1.0 (Math/exp (- x)))))
(defn- tanh [x] (Math/tanh x))

(defn- gate [params key x h activation]
  (let [{:keys [W b]} (get params key)
        input (into (vec x) h)]
    (check (and (= (count W) (count b) (count h)) (seq h)
                (every? #(= (count %) (count input)) W)) "Incompatible gate dimensions.")
    (mapv #(activation (+ %1 %2)) (mv W input) b)))

(defn lstm-step
  "One LSTM update. Gates :i :f :o :g each contain {:W rows :b biases}
  with columns ordered [input..., previous-hidden...]."
  [params x {:keys [h c]}]
  (check (= (count h) (count c)) "Invalid LSTM state.")
  (let [i (gate params :i x h sigmoid)
        f (gate params :f x h sigmoid)
        o (gate params :o x h sigmoid)
        g (gate params :g x h tanh)
        cell (mapv + (mapv * f c) (mapv * i g))]
    {:c cell :h (mapv * o (mapv tanh cell))}))

(defn gru-step
  "Return the next hidden vector. Gates :z :r :g use the LSTM layout.
  Reset before projection. z is the fraction of old state retained."
  [params x h]
  (let [z (gate params :z x h sigmoid)
        r (gate params :r x h sigmoid)
        g (gate params :g x (mapv * r h) tanh)]
    (mapv #(+ (* %1 %2) (* (- 1.0 %1) %3)) z h g)))

;; 1.6  Direct stiffness and mesh message passing

(defn- gaussian-solve [a b]
  (let [n (count b)
        scale (reduce max 0.0 (map abs (mapcat identity a)))]
    (loop [k 0 rows (mapv conj a b)]
      (if (= k n)
        (triangular-solve (mapv pop rows) (mapv peek rows) false)
        (let [pivot (apply max-key #(abs ((rows %) k)) (range k n))
              row (rows pivot)
              diagonal (row k)]
          (check (> (abs diagonal) (* 1e-14 scale)) "Singular stiffness. Check restraints.")
          (recur (inc k)
                 (reduce (fn [matrix i]
                           (let [r (matrix i)]
                             (assoc matrix i (axpy r (/ (- (r k)) diagonal) row))))
                         (assoc rows pivot (rows k) k row) (range (inc k) n))))))))

(defn- member-data [nodes [i j E A]]
  (let [[dx dy] (mapv - (nodes j) (nodes i))
        length (Math/hypot dx dy)]
    (check (every? pos? [E A length]) "Invalid truss member.")
    {:dofs [(* 2 i) (inc (* 2 i)) (* 2 j) (inc (* 2 j))]
     :direction (mapv #(/ % length) [(- dx) (- dy) dx dy])
     :stiffness (/ (* (double E) A) length)}))

(defn- assemble-member [k {:keys [dofs direction stiffness]}]
  (reduce (fn [matrix [i j]]
            (update-in matrix [(dofs i) (dofs j)]
                       + (* stiffness (direction i) (direction j))))
          k (for [i (range 4) j (range 4)] [i j])))

(defn solve-2d-truss-fem
  "Linear pin-jointed truss. :nodes and :loads are [x y] pairs per node,
  :members are [start end E area], :fixed lists [node axis] zero restraints
  (0=x, 1=y). Positive :axial-forces denote tension. Reactions are K u - f."
  [{:keys [nodes loads members fixed]}]
  (check (and (seq nodes) (= (count nodes) (count loads))
              (every? #(= 2 (count %)) (concat nodes loads))
              (every? (fn [[i axis]] (and (nat-int? i) (< i (count nodes)) (#{0 1} axis))) fixed))
         "Invalid nodes, loads or supports.")
  (let [n (* 2 (count nodes))
        nodes (vec nodes)
        bars (mapv #(member-data nodes %) members)
        k (reduce assemble-member (vec (repeat n (zeros n))) bars)
        force (vec (mapcat identity loads))
        fixed-ids (set (map (fn [[i axis]] (+ (* 2 i) axis)) fixed))
        free (vec (remove fixed-ids (range n)))
        reduced-k (mapv #(mapv (k %) free) free)
        solution (gaussian-solve reduced-k (mapv force free))
        u (reduce-kv #(assoc %1 (free %2) %3) (zeros n) solution)
        pairs (fn [v] (mapv vec (partition 2 v)))
        axial (fn [{:keys [dofs direction stiffness]}]
                (* stiffness (dot direction (mapv u dofs))))]
    {:displacements (pairs u) :axial-forces (mapv axial bars)
     :reactions (pairs (mapv - (mv k u) force))}))

(defn mpnn-layer
  "Synchronous directed message passing. Edges are [source target attributes].
  message takes (source-state target-state attributes) and returns a vector
  of width m. update-node takes (old-state sum-of-incoming-messages)."
  [nodes edges m message update-node]
  (check (pos-int? m) "Invalid message width.")
  (let [nodes (vec nodes)
        send-edge (fn [sums [i j attributes]]
                    (let [v (message (nodes i) (nodes j) attributes)]
                      (check (= m (count v)) "Message width mismatch.")
                      (update sums j #(mapv + % v))))
        sums (reduce send-edge (vec (repeat (count nodes) (zeros m))) edges)]
    (mapv update-node nodes sums)))

;; 1.7  Strong-form bar residual and inverse identification

(defn pinn-bar-residual
  "Central difference for (E A u')' + q at an interior point of a uniform
  bar. u is a scalar displacement function and q is local force per length."
  [u x E A q h]
  (check (every? pos? [E A h]) "Invalid bar or step size.")
  (+ q (* (double E) A (/ (+ (u (- x h)) (u (+ x h)) (* -2.0 (u x))) (sq h)))))

(defn inverse-identify-E
  "Fit u = force * x / (area * E) from [x measured-u] pairs for an end-loaded
  fixed bar. Gradient descent in scaled compliance (initial-E / E) uses
  curvature-normalized steps. :tol is relative to the fitted compliance."
  [observations {:keys [force area initial-E learning-rate tol max-iter]
                 :or {learning-rate 0.5 tol 1e-10 max-iter 200}}]
  (check (and (seq observations) (every? pos? [area initial-E tol]) (pos-int? max-iter)
              (< 0 learning-rate 2)) "Invalid identification inputs.")
  (let [basis (mapv #(/ (* (double force) (first %)) (* (double area) initial-E)) observations)
        measured (mapv second observations)
        curvature (dot basis basis)]
    (check (pos? (dot basis measured)) "Observations do not identify a positive modulus.")
    (loop [step 0 c 1.0]
      (let [residual (axpy measured (- c) basis)
            descent (/ (dot basis residual) curvature)
            done? (<= (abs descent) (* tol c))]
        (if (or done? (= step max-iter))
          {:E (/ initial-E c) :iterations step :converged? done? :mse (mean (map sq residual))}
          (recur (inc step) (max (* 0.5 c) (+ c (* learning-rate descent)))))))))

;; 1.8  Fisher information, effective independence and reliability

(defn- fisher-factor [fim]
  (try
    (let [l (cholesky fim)]
      (when (every? #(> (sq (get-in l [% %])) (* 1e-14 (get-in fim [% %])))
                    (range (count l)))
        l))
    (catch IllegalArgumentException _ nil)))

(defn- jacobi-rotation [matrix [i j]]
  ;; Orthogonal similarity transform annihilating a single off-diagonal pair.
  (let [a ((matrix i) i) b ((matrix i) j) d ((matrix j) j)]
    (if (zero? b)
      matrix
      (let [tau (/ (- d a) (* 2.0 b))
            t (/ (if (neg? tau) -1.0 1.0) (+ (abs tau) (Math/hypot 1.0 tau)))
            c (/ 1.0 (Math/hypot 1.0 t))
            s (* c t)
            rotate (fn [m k]
                     (let [x ((matrix k) i) y ((matrix k) j)
                           u (- (* c x) (* s y)) v (+ (* s x) (* c y))]
                       (-> m (assoc-in [k i] u) (assoc-in [i k] u)
                           (assoc-in [k j] v) (assoc-in [j k] v))))]
        (-> (reduce rotate matrix (remove #{i j} (range (count matrix))))
            (assoc-in [i i] (- a (* t b))) (assoc-in [j j] (+ d (* t b)))
            (assoc-in [i j] 0.0) (assoc-in [j i] 0.0))))))

(defn- symmetric-eigenvalues [matrix]
  (let [ids (range (count matrix))
        pairs (for [i ids j (range i)] [i j])
        diagonal (fn [m] (mapv #((m %) %) ids))
        threshold (* 1e-14 (reduce max (diagonal matrix)))]
    (loop [m matrix sweep 0]
      (if (every? #(<= (abs (get-in m %)) threshold) pairs)
        (vec (sort (diagonal m)))
        (do
          (check (< sweep 50) "Jacobi eigenvalue iteration did not converge.")
          (recur (reduce jacobi-rotation m pairs) (inc sweep)))))))

(defn fisher-d-optimality
  "For sensitivity rows with independent unit noise, return Fisher matrix
  Phiᵀ Phi, ascending eigenvalues, determinant and log determinant.
  Numerically rank-deficient designs score zero."
  [rows]
  (check (rectangular? rows) "Expected nonempty sensitivity rows.")
  (let [fim (gram (transpose rows))
        l (fisher-factor fim)
        log-det (if l
                  (* 2.0 (reduce + (map-indexed #(Math/log (%2 %1)) l)))
                  Double/NEGATIVE_INFINITY)]
    {:fim fim :eigenvalues (symmetric-eigenvalues fim)
     :determinant (Math/exp log-det) :log-determinant log-det}))

(defn efi-sensor-placement
  "Remove one minimum-leverage row at a time. Returns original :selected
  indices, their final :scores, and :removed indices in elimination order."
  [rows target]
  (check (and (rectangular? rows) (pos-int? target)
              (<= (count (first rows)) target (count rows))) "Invalid sensor count.")
  (let [rows (vec rows)]
    (loop [ids (vec (range (count rows))) removed []]
      (let [active (mapv rows ids)
            l (fisher-factor (gram (transpose active)))]
        (check l "EFI requires full column rank.")
        ;; diag(Phi F^-1 Phiᵀ) via forward solves, without forming an inverse.
        (let [scores (mapv (fn [row]
                             (let [z (triangular-solve l (vec row) true)] (dot z z))) active)]
          (if (= target (count ids))
            {:selected ids :scores scores :removed removed}
            (let [i (apply min-key scores (range (count ids)))]
              (recur (into (subvec ids 0 i) (subvec ids (inc i))) (conj removed (ids i))))))))))

(defn- normal-cdf [x]
  ;; Integrate the normal density by series near zero. In the tails use
  ;; Laplace's continued fraction for the Mills ratio to avoid cancellation.
  (let [z (abs (double x))
        density (/ (Math/exp (* -0.5 z z)) (Math/sqrt (* 2.0 Math/PI)))
        tail (if (< z 2.0)
               (loop [k 1 term z sum z]
                 (let [next-term (* term (/ (sq z) (+ 1 (* 2 k))))]
                   (if (< next-term 1e-17)
                     (- 0.5 (* density sum))
                     (recur (inc k) next-term (+ sum next-term)))))
               (/ density (reduce #(+ z (/ %2 %1)) z (range 100 0 -1))))]
    (if (pos? x) (- 1.0 tail) tail)))

(defn form-reliability
  "Hasofer-Lind iteration for independent normal variables, failure g(x) <= 0.
  The limit-state function takes one vector. :h is a central-difference step
  in standard normal space. Check :converged? for nonlinear limit states."
  ([g means stds] (form-reliability g means stds {}))
  ([g means stds {:keys [tol h max-iter] :or {tol 1e-9 h 1e-5 max-iter 100}}]
   (check (and (seq means) (= (count means) (count stds)) (every? pos? stds)
               (pos? h) (pos? tol) (pos-int? max-iter)) "Invalid FORM options.")
   (let [physical (fn [u] (mapv #(+ %1 (* %2 %3)) means stds u))
         limit (comp g physical)
         sign (if (neg? (g means)) -1.0 1.0)
         n (count means)]
     (loop [step 1 u (zeros n)]
       (let [partial-g (fn [i] (/ (- (limit (update u i + h)) (limit (update u i - h))) (* 2.0 h)))
             grad (mapv partial-g (range n))
             magnitude (dot grad grad)]
         (check (pos? magnitude) "Zero FORM gradient.")
         (let [v (axpy (zeros n) (/ (- (dot grad u) (limit u)) magnitude) grad)
               done? (<= (distance2 u v) (sq tol))
               beta (* sign (norm v))]
           (if (or done? (= step max-iter))
             {:beta beta :pf (normal-cdf (- beta)) :design-point (physical v)
              :iterations step :converged? done?}
             (recur (inc step) v))))))))
