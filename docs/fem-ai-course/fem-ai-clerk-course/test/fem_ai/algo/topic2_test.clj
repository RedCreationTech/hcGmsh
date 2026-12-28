(ns fem-ai.algo.topic2-test
  (:require [clojure.test :refer [deftest is testing]]
            [fem-ai.algo.topic2 :as t]))

(defn- near?
  ([a b] (near? a b 1e-10))
  ([a b tolerance] (<= (Math/abs (double (- a b))) tolerance)))

(defn- close-vector? [a b]
  (and (= (count a) (count b)) (every? true? (map near? a b))))

(deftest poisson-dirichlet-test
  (doseq [solve [t/solve-poisson-fdm t/solve-poisson-fem-1d]]
    (testing "Both boundary loads reach the same row on a two-element mesh"
      (let [opts {:length 2 :left 2 :right 4}]
        (is (= [2 4] (solve 1 (constantly 2) opts)))
        (is (close-vector? [2 4 4] (solve 2 (constantly 2) opts)))
        ;; u(x) = 2 + 3x - x²
        (is (close-vector? [2 3.25 4 4.25 4] (solve 4 (constantly 2) opts)))))
    (is (thrown? IllegalArgumentException (solve 0 identity)))))

(defn- sine-error [solve n]
  (let [exact #(Math/sin (* Math/PI %))
        u (solve n #(* Math/PI Math/PI (exact %)))]
    (apply max (for [i (range n)]
                 (Math/abs (- (exact (/ (+ i 0.5) n))
                              (* 0.5 (+ (u i) (u (inc i))))))))))

(deftest poisson-convergence-test
  (testing "P1 load integration is exact for a quadratic source"
    (let [u (t/solve-poisson-fem-1d 8 #(* 12 % %))]
      (doseq [i (range 9)
              :let [x (/ i 8.0)]]
        (is (near? (- x (Math/pow x 4)) (u i))))))
  (testing "Halving h quarters the maximum midpoint error"
    (doseq [solve [t/solve-poisson-fem-1d t/solve-poisson-fdm]]
      (let [coarse (sine-error solve 16)
            fine (sine-error solve 32)]
        (is (< 0.0 fine 0.002))
        (is (< 3.9 (/ coarse fine) 4.1))))))

(deftest parabolic-hyperbolic-and-pinn-test
  (let [pulse [0 0 1 0 0]
        rest-state [0 0 0 0 0]]
    (is (close-vector? [0 0.25 0.5 0.25 0] (t/heat-parabolic-step pulse 1 0.5 0.0625)))
    (is (close-vector? [0 1 0 1 0] (t/wave-hyperbolic-step rest-state pulse 2 0.5 0.25)))
    (is (close-vector? [0 1 -1 1 0] (t/wave-hyperbolic-step pulse pulse 1 1 1))))
  (let [linear [2 3 4 5]]
    (is (close-vector? linear (t/heat-parabolic-step linear 0.2 1 1)))
    (is (close-vector? linear (t/wave-hyperbolic-step linear linear 1 1 1))))
  (is (= -5 (t/pinn-1d-residual 2 3)))
  (is (near? 0 (t/pinn-1d-residual #(* % (- 1 %)) (constantly 2) 0.5 0.01)))
  (is (thrown? IllegalArgumentException (t/heat-parabolic-step [0 1 0] 1 0 1))))

(deftest burgers-forward-test
  (let [u [0 2 -1 0]]
    (testing "Upwinding follows the sign of the local velocity"
      (is (close-vector? [0 1.55 -0.86 0] (t/burgers-fd-step u 0.1 1 0.1))))
    (is (close-vector? [0 2.05 -1.06 0] (t/burgers-fd-step u 0.1 1 0.1 :central))))
  (is (near? 0 (t/burgers-pinn-residual 2 -5 3 4 0.25)))
  (is (near? -1 (t/burgers-pinn-residual 2 -5 3 4 0.5))))

(deftest burgers-inverse-test
  (doseq [scheme [:central :upwind]
          nu [0.0 0.037 0.1]]
    (let [initial (mapv #(Math/sin (* Math/PI % 0.1)) (range -10 11))
          snapshots (take 15 (iterate #(t/burgers-fd-step % nu 0.1 0.005 scheme) initial))]
      (is (near? nu (t/burgers-inverse-viscosity snapshots 0.1 0.005 scheme)))))
  (testing "A growing isolated spike would imply negative diffusion"
    (is (zero? (t/burgers-inverse-viscosity [[0 1 0] [0 2 0]] 1 0.1 :central))))
  (is (thrown? IllegalArgumentException (t/burgers-inverse-viscosity [[1 1 1] [1 1 1]] 1 1)))
  (is (thrown? IllegalArgumentException (t/burgers-inverse-viscosity [[0 1 0]] 1 1))))

(deftest kirsch-test
  (testing "Traction-free rim and transverse stress concentration"
    (let [{:keys [sigma-rr sigma-tt tau-rt von-mises kt]}
          (t/kirsch-plate-hole-stress 10 2 2 (/ Math/PI 2))]
      (is (near? 3.0 kt))
      (is (near? 30 sigma-tt))
      (is (near? 30 von-mises))
      (is (near? 0 sigma-rr))
      (is (near? 0 tau-rt)))
    (is (near? -10 (:sigma-tt (t/kirsch-plate-hole-stress 10 2 2 0)))))
  (testing "Off-axis shear and remote uniaxial stress"
    (let [{:keys [sigma-rr sigma-tt tau-rt von-mises]}
          (t/kirsch-plate-hole-stress 8 1 2 (/ Math/PI 4))]
      (is (close-vector? [3 5 -5.25] [sigma-rr sigma-tt tau-rt]))
      (is (near? (Math/sqrt (+ 19 (* 3 5.25 5.25))) von-mises)))
    (is (near? 8 (:von-mises (t/kirsch-plate-hole-stress 8 1 1e7 0.7)))))
  (is (thrown? IllegalArgumentException (t/kirsch-plate-hole-stress 1 2 1 0))))

(deftest variational-losses-test
  (let [points [{:weight 2 :strain [0.1 0 0.2] :stress [10 3 5] :mixed-stress [10 3 5]}
                {:weight 0.5 :strain [0 1 0] :stress [0 4 0] :mixed-stress [0 4 0]}]]
    (is (near? 1.5 (t/dem-potential-energy points 1.5)))
    (is (near? 1.5 (t/mdem-mixed-loss points 1.5 10)))
    (is (near? 21.5 (t/mdem-mixed-loss (assoc-in points [1 :mixed-stress] [0 4 2]) 1.5 10)))))

(deftest triangle-quadrature-test
  (testing "All monomials through degree two on the reference triangle"
    (let [vertices [[0 0] [1 0] [0 1]]]
      (doseq [[f integral] [[(constantly 1) 1/2] [(fn [x _] x) 1/6] [(fn [_ y] y) 1/6]
                            [(fn [x _] (* x x)) 1/12] [* 1/24] [(fn [_ y] (* y y)) 1/12]]]
        (is (near? integral (t/triangle-gauss-quadrature vertices f)))
        (is (near? integral (t/triangle-gauss-quadrature (reverse vertices) f))))))
  (is (near? 6 (t/triangle-gauss-quadrature [[1 1] [5 1] [1 4]] (constantly 1))))
  (is (zero? (t/triangle-gauss-quadrature [[1 1] [2 2] [3 3]] +))))

(deftest consolidation-test
  (let [solution (fn [z t] (t/terzaghi-consolidation-u z t 0.8 2 100))
        degrees (map #(:U (solution 1 %)) [0 0.01 0.1 0.5 1 2 10 100])]
    (is (apply < degrees))
    (is (near? 0 (first degrees)))
    (is (near? 1 (last degrees)))
    (is (near? 100 (:u (solution 1 0))))
    (is (near? 0 (:u (solution 0 1))))
    (is (near? 0 (:u (solution 2 100))))
    (is (near? 0.2 (:tv (solution 1 1))))
    (is (near? 0.504088 (:U (solution 1 1)) 1e-6))
    (testing "The depth-integrated pressure agrees with the series for U"
      (let [midpoints (map #(/ (+ % 0.5) 100.0) (range 200))
            mean (/ (reduce + (map #(:u (solution % 1)) midpoints)) 200)]
        (is (near? (:U (solution 1 1)) (- 1 (/ mean 100)) 2e-6))))))

(deftest causal-weight-test
  (let [weights (t/causal-pinn-weights [2 0 4 100] 0.5)]
    (is (close-vector? [1 (Math/exp -1) (Math/exp -1) (Math/exp -3)] weights))
    (is (apply >= weights)))
  (is (empty? (t/causal-pinn-weights [] 1)))
  (is (close-vector? [1 1 1] (t/causal-pinn-weights [1 2 3] 0))))

(deftest cylinder-flow-test
  (let [flow (fn [x y] (let [{:keys [psi u v cp]} (t/laminar-cylinder-potential-flow 2 1 x y)]
                         [psi u v cp]))]
    (is (close-vector? [0 0 0 1] (flow 1 0)))
    (is (close-vector? [0 4 0 -3] (flow 0 1)))
    (is (close-vector? [1 2 -1 -0.25] (flow 1 1)))
    (is (close-vector? [0 2 0 0] (flow 1e7 0)))
    (is (thrown? IllegalArgumentException (flow 0 0)))))

(deftest periodic-laplacian-test
  (let [grid [[1 0 0 0] [0 0 0 0] [0 0 0 0]]
        lap (t/laplacian-2d-periodic grid 0.5)]
    (is (= [[-16.0 4.0 0.0 4.0] [4.0 0.0 0.0 0.0] [4.0 0.0 0.0 0.0]] lap))
    (is (zero? (reduce + (mapcat identity lap)))))
  (is (= [[0.0 0.0]] (t/laplacian-2d-periodic [[2 2]])))
  (is (thrown? IllegalArgumentException (t/laplacian-2d-periodic [[1] [1 2]]))))

(deftest polynomial-reaction-test
  (testing "Uniform fields isolate local reactions and simultaneous updates"
    (let [[u v] (t/gray-scott-pi-step [[[0.5]] [[0.25]]] {:feed 0.04 :kill 0.06 :dt 2})]
      (is (near? 0.4775 (get-in u [0 0])))
      (is (near? 0.2625 (get-in v [0 0]))))
    (let [[u v] (t/fhn-pi-step [[[1]] [[0.5]]] {:dt 0.3 :current 0.1})]
      (is (near? 1.08 (get-in u [0 0])))
      (is (near? 0.5312 (get-in v [0 0])))))
  (testing "Periodic diffusion and reaction exchange conserve total u+v without feed or kill"
    (let [[u v] (t/gray-scott-pi-step [[[1 0 0]] [[0 1 0]]] {:feed 0 :kill 0})]
      (is (close-vector? [0.68 0.16 0.16] (first u)))
      (is (close-vector? [0.08 0.84 0.08] (first v))))
    (let [[u v] (t/gray-scott-pi-step [[[1 0.3]] [[0.2 1]]] {:feed 0 :kill 0})]
      (is (near? 2.5 (reduce + (concat (first u) (first v)))))))
  (is (thrown? IllegalArgumentException (t/fhn-pi-step [[[1]] [[0 1]]] {}))))

(deftest mlp-forward-test
  (let [layers [{:weights [[1 -1] [0 2]] :bias [1 -1]}
                {:weights [[3 -2]] :bias [4]}]]
    (is (close-vector? [(- 4 (* 2 (Math/tanh 3.0)))] (t/mlp-tanh-forward layers [1 2])))
    (is (thrown? IllegalArgumentException (t/mlp-tanh-forward layers [1]))))
  (is (= [2 3] (t/mlp-tanh-forward [] [2 3]))))

(deftest deeponet-linear-interpolation-test
  ;; [a b] -> [a b-a], y -> [1 y] represents the linear interpolant.
  (let [model {:branch [{:weights [[1 0] [-1 1]] :bias [0 0]}]
               :trunk [{:weights [[0] [1]] :bias [1 0]}]}
        evaluate #(t/deeponet-eval model %1 [%2])]
    (doseq [y [0 0.2 0.5 0.75 1]]
      (is (near? (+ 2 (* 3 y)) (evaluate [2 5] y)))
      (is (near? (+ (* 2 (evaluate [2 5] y)) (evaluate [-1 3] y))
                 (evaluate [3 13] y))))
    (is (near? 4.5 (t/deeponet-eval (assoc model :bias 1) [2 5] [0.5])))
    (is (thrown? IllegalArgumentException (t/deeponet-eval (assoc model :trunk []) [2 5] [0])))))

(deftest complex-arithmetic-test
  (is (= [4 1] (t/complex-add [1 2] [3 -1])))
  (is (= [5 5] (t/complex-mul [1 2] [3 -1])))
  (is (= [3 -4] (t/complex-conj [3 4])))
  (is (= 25 (t/complex-abs2 [3 4])))
  (is (= [25 0] (t/complex-mul [3 4] (t/complex-conj [3 4])))))

(defn- close-state? [a b]
  (close-vector? (mapcat identity a) (mapcat identity b)))

(deftest gates-test
  (let [zero-state [[1 0] [0 0]]
        one-state [[0 0] [1 0]]
        state (t/qubit-from-angles 1.1 -0.73)]
    (is (= one-state (t/apply-gate t/gate-X zero-state)))
    (is (= [[0 0] [0 1]] (t/apply-gate t/gate-Y zero-state)))
    (is (= [[0 0] [-1 0]] (t/apply-gate t/gate-Z one-state)))
    (is (close-state? one-state (t/apply-gate (t/gate-RY Math/PI) zero-state)))
    (is (close-state? (t/qubit-from-angles (/ Math/PI 2) 0)
                      (t/apply-gate t/gate-H zero-state)))
    (doseq [gate [t/gate-H t/gate-X t/gate-Y t/gate-Z]]
      (is (close-state? state (t/apply-gate gate (t/apply-gate gate state)))))
    (is (close-state? state (t/apply-gate (t/gate-RY -0.8)
                                          (t/apply-gate (t/gate-RY 0.8) state))))
    (doseq [gate [t/gate-H t/gate-X t/gate-Y t/gate-Z (t/gate-RY 0.8)]
            input [zero-state one-state state]]
      (let [{:keys [p0 p1]} (t/born-probs (t/apply-gate gate input))]
        (is (near? 1 (+ p0 p1)))))))

(deftest bloch-and-born-test
  (doseq [[theta phi xyz] [[0 0 [0 0 1]] [Math/PI 0 [0 0 -1]]
                           [(/ Math/PI 2) 0 [1 0 0]]
                           [(/ Math/PI 2) (/ Math/PI 2) [0 1 0]]]]
    (is (close-vector? xyz (t/bloch-coords (t/qubit-from-angles theta phi)))))
  (let [{:keys [p0 p1]} (t/born-probs (t/qubit-from-angles (/ Math/PI 3) 0.4))]
    (is (near? 0.75 p0))
    (is (near? 0.25 p1))))

(deftest double-slit-test
  (is (near? 1 (t/double-slit-intensity 0 1 5 1)))
  (is (near? 0 (t/double-slit-intensity (Math/asin 0.1) 1 5)))
  (is (near? 1 (t/double-slit-intensity (Math/asin 0.2) 1 5)))
  (is (near? 0 (t/double-slit-intensity (Math/asin 0.5) 1 4 2)))
  (is (near? (t/double-slit-intensity 0.1 1 5 1)
             (t/double-slit-intensity -0.1 1 5 1))))
