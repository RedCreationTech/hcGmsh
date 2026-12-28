(ns fem-ai.algo.topic2
  "Numerical methods on immutable vectors. Angles are in radians. Explicit
  time steppers leave the choice of a stable time step to the caller.")

(defn- check [condition message]
  (when-not condition
    (throw (IllegalArgumentException. message))))

(defn- sq [x] (* x x))

(defn- dot [a b]
  (check (= (count a) (count b)) "Incompatible vector sizes")
  (reduce + 0.0 (map * a b)))

;; 2.1 Elliptic, parabolic and hyperbolic equations

(defn- solve-stiffness
  "Thomas elimination for the uniform Dirichlet stencil [-1 2 -1].
  The endpoints are prescribed and the RHS contains only interior loads."
  [loads left right]
  (let [n (count loads)
        ;; Each row stores the transformed diagonal and right-hand side.
        rows (reduce (fn [rows load]
                       (let [[d b] (peek rows)]
                         (conj rows [(- 2.0 (/ 1.0 d)) (+ load (/ b d))])))
                     [[2.0 (+ left (first loads))]]
                     (rest loads))]
    (loop [i (dec n), solution (list right)]
      (if (neg? i)
        (vec (cons left solution))
        (let [[d b] (rows i)]
          (recur (dec i) (cons (/ (+ b (first solution)) d) solution)))))))

(defn- poisson [n f {:keys [length left right]
                     :or {length 1.0 left 0.0 right 0.0}} load-at]
  (check (and (pos-int? n) (pos? length)) "Expected positive interval count and length")
  (if (= 1 n)
    [left right]
    (let [h (/ (double length) n)]
      (solve-stiffness (map #(load-at f (* h %) h) (range 1 n)) left right))))

(defn solve-poisson-fdm
  "Solve -u'' = f(x) by centered differences on n equal intervals.
  Return n+1 nodal values. Options are :length (1), :left and :right (0)."
  ([n f] (solve-poisson-fdm n f {}))
  ([n f opts]
   (poisson n f opts (fn [source x h] (* h h (source x))))))

(defn- hat-load [f x h]
  ;; Integrate f times the two halves of the P1 hat with two Gauss points
  ;; per element. Multiply by h to scale the stiffness matrix to [-1 2 -1].
  (let [a (- 0.5 (/ 0.5 (Math/sqrt 3.0)))]
    (* 0.5 h h
       (reduce + (for [s [a (- 1.0 a)]]
                   (* (- 1.0 s) (+ (f (- x (* h s))) (f (+ x (* h s))))))))))

(defn solve-poisson-fem-1d
  "P1 Galerkin solution of -u'' = f(x) on n uniform elements. Return the
  hat coefficients including endpoints. Options match solve-poisson-fdm."
  ([n f] (solve-poisson-fem-1d n f {}))
  ([n f opts] (poisson n f opts hat-load)))

(defn- check-grid [u dx dt]
  (check (and (vector? u) (<= 3 (count u)) (pos? dx) (pos? dt))
         "Expected a vector with interior nodes and positive dx and dt"))

(defn- interior-step [u step]
  (into [(first u)]
        (concat (map step (range 1 (dec (count u)))) [(peek u)])))

(defn- second-difference [u i]
  (- (+ (u (dec i)) (u (inc i))) (* 2.0 (u i))))

(defn heat-parabolic-step
  "Forward Euler step for u_t = alpha u_xx with fixed endpoints.
  For stability choose alpha dt / dx² <= 1/2."
  [u alpha dx dt]
  (check-grid u dx dt)
  (check (not (neg? alpha)) "Negative diffusivity")
  (let [r (/ (* alpha dt) (sq dx))]
    (interior-step u #(+ (u %) (* r (second-difference u %))))))

(defn wave-hyperbolic-step
  "Centered step for u_tt = c² u_xx from two time levels. Endpoints stay
  fixed. For stability choose |c| dt / dx <= 1."
  [previous u c dx dt]
  (check-grid u dx dt)
  (check (= (count previous) (count u)) "Wave time levels must have equal size")
  (let [r (sq (/ (* c dt) dx))]
    (interior-step u #(+ (- (* 2.0 (u %)) (nth previous %))
                         (* r (second-difference u %))))))

(defn pinn-1d-residual
  "Pointwise residual -u_xx - f. Supply the derivative and source values
  directly, or functions u, f and a query x with difference spacing h."
  ([u-xx source] (- (- u-xx) source))
  ([u f x h]
   (check (pos? h) "Expected positive spacing")
   (pinn-1d-residual (/ (- (+ (u (- x h)) (u (+ x h))) (* 2.0 (u x))) (sq h))
                     (f x))))

;; 2.2 Viscous Burgers equation

(defn burgers-pinn-residual
  "Residual at a point given u and its time and space derivatives."
  [u u-t u-x u-xx nu]
  (- (+ u-t (* u u-x)) (* nu u-xx)))

(defn- burgers-derivatives [u i dx scheme]
  (let [l (u (dec i)), v (u i), r (u (inc i))
        slope (case scheme
                :upwind (if (neg? v) (- r v) (- v l))
                :central (* 0.5 (- r l)))]
    [(/ slope dx) (/ (second-difference u i) (sq dx))]))

(defn burgers-fd-step
  "Euler step with :upwind (default) or :central advection, centered
  diffusion and fixed endpoints."
  ([u nu dx dt] (burgers-fd-step u nu dx dt :upwind))
  ([u nu dx dt scheme]
   (check-grid u dx dt)
   (check (not (neg? nu)) "Negative viscosity")
   (interior-step u
                  (fn [i]
                    (let [[ux uxx] (burgers-derivatives u i dx scheme)]
                      (- (u i) (* dt (burgers-pinn-residual (u i) 0.0 ux uxx nu))))))))

(defn burgers-inverse-viscosity
  "Fit nonnegative nu to consecutive, equally spaced snapshot vectors.
  Use the forward scheme's derivatives and a projected gradient step with
  exact line search. The loss is quadratic in this single parameter."
  ([snapshots dx dt] (burgers-inverse-viscosity snapshots dx dt :upwind))
  ([snapshots dx dt scheme]
   (check (<= 2 (count snapshots)) "At least two snapshots required")
   (let [n (count (first snapshots))]
     (doseq [u snapshots]
       (check-grid u dx dt)
       (check (= n (count u)) "Inconsistent snapshot sizes"))
     ;; For half the sum of squared residuals, accumulate L'(0) and L''.
     (let [[gradient curvature]
           (reduce (fn [[g h] [r uxx]]
                     [(- g (* r uxx)) (+ h (sq uxx))])
                   [0.0 0.0]
                   (for [[u v] (partition 2 1 snapshots)
                         i (range 1 (dec n))
                         :let [[ux uxx] (burgers-derivatives u i dx scheme)
                               ut (/ (- (v i) (u i)) dt)]]
                     [(burgers-pinn-residual (u i) ut ux uxx 0.0) uxx]))]
       (check (pos? curvature) "Viscosity is unidentifiable without spatial curvature")
       (max 0.0 (/ (- gradient) curvature))))))

;; 2.3 Elasticity, variational losses and triangle integration

(defn kirsch-plate-hole-stress
  "Infinite plate under x-directed tension sigma. For radius r >= hole
  radius a, theta measured from x, return polar stresses, plane-stress
  von Mises stress and local hoop stress concentration sigma-tt/sigma."
  [sigma a r theta]
  (check (and (pos? a) (>= r a)) "Point must be on or outside the hole")
  (let [q (sq (/ (double a) r))
        c (Math/cos (* 2.0 theta))
        s (Math/sin (* 2.0 theta))
        p (* 0.5 sigma)
        rr (* p (- 1.0 q) (+ 1.0 (* (- 1.0 (* 3.0 q)) c)))
        kt (* 0.5 (- (+ 1.0 q) (* (+ 1.0 (* 3.0 q q)) c)))
        tt (* sigma kt)
        rt (* (- p) (- 1.0 q) (+ 1.0 (* 3.0 q)) s)]
    {:sigma-rr rr :sigma-tt tt :tau-rt rt :kt kt
     :von-mises (Math/sqrt (+ (sq rr) (sq tt) (- (* rr tt)) (* 3.0 (sq rt))))}))

(defn dem-potential-energy
  "Total strain energy minus external work. Each quadrature point has
  :weight (including Jacobian), :strain [ex ey gamma-xy] and matching
  :stress [sx sy tau-xy] for linear elasticity."
  [points external-work]
  (- (reduce + 0.0 (for [{:keys [weight strain stress]} points]
                     (* 0.5 weight (dot strain stress))))
     external-work))

(defn mdem-mixed-loss
  "Add a weighted stress consistency penalty to the displacement energy.
  Each DEM point also supplies :mixed-stress from the independent stress
  field. :stress is the constitutive stress computed from :strain."
  [points external-work penalty]
  (check (not (neg? penalty)) "Negative penalty")
  (+ (dem-potential-energy points external-work)
     (* penalty
        (reduce + 0.0
                (for [{:keys [weight stress mixed-stress]} points]
                  (do
                    (check (= (count stress) (count mixed-stress)) "Incompatible stresses")
                    (* weight (reduce + (map #(sq (- %1 %2)) stress mixed-stress)))))))))

(defn triangle-gauss-quadrature
  "Integrate f(x,y) over three planar vertices with the symmetric
  degree-two, three-point triangle rule. Either orientation is accepted."
  [[[ax ay] [bx by] [cx cy] :as vertices] f]
  (check (= 3 (count vertices)) "Expected three vertices")
  (let [twice-area (Math/abs (double (- (* (- bx ax) (- cy ay))
                                        (* (- by ay) (- cx ax)))))
        sx (+ ax bx cx)
        sy (+ ay by cy)]
    ;; Barycentric permutations of (2/3, 1/6, 1/6).
    (if (zero? twice-area)
      0.0
      (* (/ twice-area 6.0)
         (reduce + (for [[x y] vertices]
                     (f (/ (+ sx (* 3 x)) 6.0) (/ (+ sy (* 3 y)) 6.0))))))))

;; 2.4 Consolidation, causal training and potential flow

(defn terzaghi-consolidation-u
  "Single drainage path of length h. z=0 is drained and z=h is sealed
  (or a symmetry plane). Return excess pressure :u, time factor :tv and
  average degree of consolidation :U. Initial excess pressure is uniform.
  Optionally set the Fourier term count to control early-time resolution."
  ([z t cv h u0] (terzaghi-consolidation-u z t cv h u0 128))
  ([z t cv h u0 terms]
   (check (and (pos? h) (<= 0 z h) (<= 0 t) (<= 0 cv) (pos-int? terms))
          "Invalid depth, time, coefficient, path length or term count")
   (let [tv (/ (* (double cv) t) (sq h))]
     (if (zero? tv)
       {:u (if (zero? z) 0.0 u0) :tv tv :U 0.0}
       (let [[pressure remaining]
             (reduce (fn [[p avg] k]
                       (let [m (* Math/PI (+ k 0.5))
                             amplitude (/ (* 2.0 (Math/exp (* (- tv) m m))) m)]
                         [(+ p (* amplitude (Math/sin (/ (* m z) h))))
                          (+ avg (/ amplitude m))]))
                     [0.0 0.0] (range terms))]
         {:u (* u0 pressure) :tv tv :U (- 1.0 remaining)})))))

(defn causal-pinn-weights
  "Weight each time slice by exp(-epsilon times the sum of earlier losses)."
  [losses epsilon]
  (check (and (<= 0 epsilon) (every? #(<= 0 %) losses)) "Expected nonnegative losses and epsilon")
  (mapv #(Math/exp (* (- epsilon) %))
        (take (count losses) (reductions + 0.0 losses))))

(defn laminar-cylinder-potential-flow
  "Inviscid incompressible flow past a cylinder of radius a at the origin.
  Return streamfunction, Cartesian velocity and pressure coefficient
  at (x,y) for uniform incident speed along the x axis."
  [speed a x y]
  (let [r2 (+ (sq x) (sq y))]
    (check (and (pos? speed) (pos? a) (>= r2 (sq a))) "Invalid speed, radius or exterior point")
    (let [q (/ (double (sq a)) r2)
          ux (- 1.0 (* q (/ (- (sq x) (sq y)) r2)))
          uy (/ (* -2.0 q x y) r2)]
      {:psi (* speed y (- 1.0 q)) :u (* speed ux) :v (* speed uy)
       :cp (- 1.0 (sq ux) (sq uy))})))

;; 2.5 Periodic reaction-diffusion systems

(defn- grid-shape [grid]
  (let [width (count (first grid))]
    (check (and (vector? grid) (pos? width)
                (every? #(and (vector? %) (= width (count %))) grid))
           "Expected a nonempty rectangular vector of row vectors")
    [(count grid) width]))

(defn laplacian-2d-periodic
  "Five-point Laplacian on a periodic rectangular grid with common spacing dx."
  ([grid] (laplacian-2d-periodic grid 1.0))
  ([grid dx]
   (check (pos? dx) "Expected positive grid spacing")
   (let [[height width] (grid-shape grid)
         scale (/ 1.0 (sq dx))]
     (mapv (fn [i]
             (let [above (grid (mod (dec i) height))
                   row (grid i)
                   below (grid (mod (inc i) height))]
               (mapv (fn [j]
                       (* scale (+ (above j) (below j)
                                   (row (mod (dec j) width))
                                   (row (mod (inc j) width))
                                   (* -4.0 (row j)))))
                     (range width))))
           (range height)))))

(defn- reaction-step [[u v] du dv dx dt reaction]
  (check (= (grid-shape u) (grid-shape v)) "Field sizes must match")
  (check (and (pos? dt) (<= 0 du) (<= 0 dv)) "Invalid time step or diffusion coefficients")
  ;; Evaluate both channels on the old fields, including the local products.
  (let [lu (laplacian-2d-periodic u dx)
        lv (laplacian-2d-periodic v dx)
        step (fn [a b lap-a lap-b]
               (let [[ra rb] (reaction a b)]
                 [(+ a (* dt (+ (* du lap-a) ra)))
                  (+ b (* dt (+ (* dv lap-b) rb)))]))
        pairs (mapv #(mapv step %1 %2 %3 %4) u v lu lv)]
    (mapv (fn [channel] (mapv #(mapv channel %) pairs)) [first second])))

(defn gray-scott-pi-step
  "Euler update [u-grid v-grid] -> [u' v'] with a local u*v*v product.
  Parameters are :du :dv :feed :kill :dx :dt."
  [fields {:keys [du dv feed kill dx dt]
           :or {du 0.16 dv 0.08 feed 0.035 kill 0.065 dx 1.0 dt 1.0}}]
  (reaction-step fields du dv dx dt
                 (fn [u v]
                   (let [uvv (* u v v)]
                     [(- (* feed (- 1.0 u)) uvv)
                      (- uvv (* (+ feed kill) v))]))))

(defn fhn-pi-step
  "FitzHugh-Nagumo Euler update on [u-grid v-grid]. Local reactions are
  u - u³/3 - v + current and epsilon*(u + a - b*v). Diffusion parameters
  are :du :dv, spacings :dx :dt."
  [fields {:keys [du dv a b epsilon current dx dt]
           :or {du 1.0 dv 0.0 a 0.7 b 0.8 epsilon 0.08 current 0.0 dx 1.0 dt 0.01}}]
  (reaction-step fields du dv dx dt
                 (fn [u v]
                   [(+ (- u (/ (* u u u) 3.0) v) current)
                    (* epsilon (- (+ u a) (* b v)))])))

;; 2.6 Operator learning

(defn mlp-tanh-forward
  "Evaluate dense layers on a feature vector. Each layer has :weights
  (one row per output) and :bias (one per row). Hidden layers use tanh,
  the output is linear and an empty network is the identity."
  [layers inputs]
  (loop [x (vec inputs), layers (seq layers)]
    (if-let [{:keys [weights bias]} (first layers)]
      (let [more (next layers)]
        (check (= (count weights) (count bias)) "Expected one bias per output")
        (recur (mapv (fn [row b]
                       (let [z (+ (dot row x) b)]
                         (if more (Math/tanh z) z)))
                     weights bias)
               more))
      x)))

(defn deeponet-eval
  "Evaluate G(u)(y) as the inner product of the branch encoding of
  sensor samples and trunk encoding of the query vector, plus scalar bias."
  [{:keys [branch trunk bias] :or {bias 0.0}} samples query]
  (+ bias (dot (mlp-tanh-forward branch samples)
               (mlp-tanh-forward trunk query))))

;; 2.7 Single-qubit statevectors and optical interference

(defn complex-add [[a b] [c d]] [(+ a c) (+ b d)])
(defn complex-mul [[a b] [c d]] [(- (* a c) (* b d)) (+ (* a d) (* b c))])
(defn complex-conj [[a b]] [a (- b)])
(defn complex-abs2 [[a b]] (+ (sq a) (sq b)))

(defn qubit-from-angles
  "Normalized state [alpha beta], each amplitude represented by [real imag]."
  [theta phi]
  (let [half (* 0.5 theta)
        s (Math/sin half)]
    [[(Math/cos half) 0.0] [(* s (Math/cos phi)) (* s (Math/sin phi))]]))

(def gate-H
  (let [s (/ 1.0 (Math/sqrt 2.0))]
    [[[s 0] [s 0]] [[s 0] [(- s) 0]]]))

(def gate-X [[[0 0] [1 0]] [[1 0] [0 0]]])
(def gate-Y [[[0 0] [0 -1]] [[0 1] [0 0]]])
(def gate-Z [[[1 0] [0 0]] [[0 0] [-1 0]]])

(defn gate-RY
  "Rotation about the Bloch sphere's y axis by theta."
  [theta]
  (let [s (Math/sin (* 0.5 theta)), c (Math/cos (* 0.5 theta))]
    [[[c 0] [(- s) 0]] [[s 0] [c 0]]]))

(defn apply-gate
  "Multiply a 2x2 complex gate matrix by a single-qubit statevector."
  [gate [alpha beta]]
  (mapv (fn [[a b]] (complex-add (complex-mul a alpha) (complex-mul b beta))) gate))

(defn born-probs
  "Computational basis probabilities of a normalized state."
  [[alpha beta]]
  {:p0 (complex-abs2 alpha) :p1 (complex-abs2 beta)})

(defn bloch-coords
  "Return [x y z] for a normalized pure state."
  [[alpha beta]]
  (let [[re im] (complex-mul (complex-conj alpha) beta)]
    [(* 2.0 re) (* 2.0 im) (- (complex-abs2 alpha) (complex-abs2 beta))]))

(defn double-slit-intensity
  "Far-field intensity at angle theta, normalized to the central maximum.
  Wavelength, center spacing and optional slit width share length units."
  ([theta wavelength spacing] (double-slit-intensity theta wavelength spacing 0.0))
  ([theta wavelength spacing width]
   (check (and (pos? wavelength) (<= 0 spacing) (<= 0 width)) "Invalid optical lengths")
   (let [phase (/ (* Math/PI (Math/sin theta)) wavelength)
         x (* width phase)
         envelope (if (zero? x) 1.0 (/ (Math/sin x) x))]
     (sq (* envelope (Math/cos (* spacing phase)))))))
