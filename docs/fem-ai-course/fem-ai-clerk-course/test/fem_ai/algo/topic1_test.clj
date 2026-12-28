(ns fem-ai.algo.topic1-test
  (:require [clojure.test :refer [deftest is testing]]
            [fem-ai.algo.topic1 :as t]))

(defn- near? [expected actual tol]
  (<= (abs (- (double expected) actual)) tol))

(defn- close-vector? [expected actual tol]
  (and (= (count expected) (count actual))
       (every? true? (map #(near? %1 %2 tol) expected actual))))

(defn- sq [x] (* x x))

(defn- predict [model x] ((:predict model) x))

;; 1.1

(deftest crane-rk4-order
  ;; The massless payload limit gives q'' + 4q = 0.
  (let [solve (fn [dt]
                (t/simulate-crane-mbd
                 {:height 3 :EI 36 :modal-mass 1 :load-mass 0 :damping 0
                  :initial [-1 0 0 0] :dt dt :duration 1.0}))
        error (fn [dt]
                (abs (+ (Math/cos 2.0) (:tip-deflection (peek (:trajectory (solve dt)))))))
        result (solve 0.13)]
    (is (< 12.0 (/ (error 0.1) (error 0.05)) 20.0))
    (is (< (error 0.025) 1e-6))
    (is (= 1.0 (:time (peek (:trajectory result)))))
    (is (near? 1 (:peak-tip-deflection result) 1e-12))
    (is (near? 12 (:peak-base-moment result) 1e-12))))

(deftest coupled-crane
  (let [params {:height 3 :EI 36 :modal-mass 2 :load-mass 1 :rope-length 2
                :damping 0 :duration 4 :dt 0.01}
        {:keys [trajectory peak-tip-deflection peak-swing-angle]}
        (t/simulate-crane-mbd (assoc params :initial [0 0 0.3 0]))
        energy (fn [{:keys [tip-deflection swing-angle velocity angular-velocity]}]
                 (+ (* 1.5 (sq velocity)) (* 2.0 (sq tip-deflection))
                    (* 2.0 velocity angular-velocity (Math/cos swing-angle))
                    (* 2.0 (sq angular-velocity))
                    (* 19.62 (- 1.0 (Math/cos swing-angle)))))]
    (is (> peak-tip-deflection 0.1))
    (is (near? 0.3 peak-swing-angle 1e-8))
    (is (every? #(near? (energy (first trajectory)) (energy %) 1e-7) trajectory))
    (testing "A constant force balances the static spring exactly"
      (let [static (t/simulate-crane-mbd (assoc params :force (constantly 2)
                                                :initial [0.5 0 0 0]))]
        (is (zero? (:peak-swing-angle static)))
        (is (near? 0.5 (:tip-deflection (peek (:trajectory static))) 1e-12))))))

;; 1.2

(deftest linear-regression
  (let [xs [[0 0] [1 0] [0 1] [1 1] [-2 3]]
        fit (t/fit-ols xs [4 6 1 3 -9])]
    (is (close-vector? [2 -3] (:weights fit) 1e-12))
    (is (near? 4 (:intercept fit) 1e-12))
    (is (near? 9 (predict fit [4 1]) 1e-12)))
  (let [ridge (t/fit-ridge [[-1] [0] [1]] [1 3 5] 2)]
    (is (near? 3 (:intercept ridge) 1e-12))
    (is (near? 1 (first (:weights ridge)) 1e-12)))
  (is (thrown? IllegalArgumentException (t/fit-ols [[1] [1]] [2 3])))
  (is (near? 2.5 (predict (t/fit-ridge [[1] [1]] [2 3] 0.01) [1]) 1e-12)))

(deftest feature-dimensions
  (let [xs [[0] [1]] ys [1 2]]
    (doseq [fit [t/fit-ols t/fit-decision-stump t/fit-svr-rbf]]
      (is (thrown? IllegalArgumentException (predict (fit xs ys) [1 2]))))
    (is (thrown? IllegalArgumentException (t/predict-knn xs ys [] 1)))
    (is (thrown? IllegalArgumentException
                 (t/predict-gpr-rbf (t/fit-gpr-rbf xs ys) [0 1])))))

(deftest neighbors-and-stumps
  (let [xs [[1 0] [1 3] [1 1] [1 2]] ys [0 6 2 4]
        stump (t/fit-decision-stump xs ys)]
    (is (near? 5 (t/predict-knn xs ys [1 2.4] 2) 1e-12))
    (is (thrown? IllegalArgumentException (t/predict-knn xs ys [1 0] 5)))
    (is (= 1 (:feature stump)))
    (is (near? 1.5 (:threshold stump) 1e-12))
    (is (close-vector? [1 5 1 5] (map (:predict stump) xs) 1e-12))
    (is (near? 3 (predict (t/fit-decision-stump [[0] [0]] [2 4]) [1]) 1e-12))))

(deftest gp-posterior
  (testing "One observation with variance 4 and noise variance 1"
    (let [fit (t/fit-gpr-rbf [[0]] [5] {:variance 4 :sigma 1})
          here (t/predict-gpr-rbf fit [0])
          far (t/predict-gpr-rbf fit [10])]
      (is (near? 4 (:mean here) 1e-12))
      (is (near? (Math/sqrt 0.8) (:std here) 1e-12))
      (is (near? 0 (:mean far) 1e-12))
      (is (near? 2 (:std far) 1e-12))))
  (testing "Two noiseless points with cross-covariance 1/2"
    (let [x (Math/sqrt (* 2.0 (Math/log 2.0)))
          fit (t/fit-gpr-rbf [[0] [x]] [1 2] {:sigma 0})
          mid (t/predict-gpr-rbf fit [(/ x 2)])
          k (Math/pow 0.5 0.25)]
      (is (close-vector? [0 2] (:alpha fit) 1e-12))
      (is (near? (* 2 k) (:mean mid) 1e-12))
      (is (near? (- 1.0 (/ (* 4 k k) 3.0)) (sq (:std mid)) 1e-12))
      (is (< (:std (t/predict-gpr-rbf fit [x])) 1e-7))))
  (is (thrown? IllegalArgumentException (t/fit-gpr-rbf [[1] [1]] [1 2] {:sigma 0}))))

(deftest repeated-gp-observations
  ;; Two readings at the same location halve the effective noise variance.
  (let [fit (t/fit-gpr-rbf [[0] [0]] [1 3] {:sigma 1})
        {:keys [mean std]} (t/predict-gpr-rbf fit [0])]
    (is (near? (/ 4.0 3) mean 1e-12))
    (is (near? (/ 1.0 3) (sq std) 1e-12))))

(deftest epsilon-svr-dual
  (let [xs [[-1] [1]]
        fit (t/fit-svr-rbf xs [2 4] {:C 10 :epsilon 0.2})
        bounded (t/fit-svr-rbf xs [2 4] {:C 0.1 :epsilon 0.2})
        flat (t/fit-svr-rbf xs [2 4] {:epsilon 1.1})]
    (is (:converged? fit))
    (is (near? 0 (reduce + (:alpha fit)) 1e-12))
    (is (close-vector? [2.2 3.8] (map (:predict fit) xs) 1e-10))
    (is (close-vector? [-0.1 0.1] (:alpha bounded) 1e-12))
    (is (close-vector? [0 0] (:alpha flat) 1e-12))
    (is (near? 3 (predict flat [10]) 1e-12)))
  (let [xs [[-2] [-1] [0] [1] [2]] ys [4 1 0 1 4]
        fit (t/fit-svr-rbf xs ys {:C 20 :epsilon 0.01})]
    (is (:converged? fit))
    (is (close-vector? ys (map (:predict fit) xs) 0.010001))))

;; 1.3

(deftest forest-and-boosting
  (let [xs (mapv vector (range 20))
        ys (mapv #(if (< % 10) 1 5) (range 20))
        forest #(t/fit-rf-stumps xs ys {:seed % :n-trees 64})
        forecasts #(mapv (:predict %) xs)
        fit (forest 42)
        boost #(t/fit-gbdt xs ys {:learning-rate 0.5 :n-trees %})]
    (is (= 64 (count (:trees fit))))
    (is (= (forecasts fit) (forecasts (forest 42))))
    (is (not= (forecasts fit) (forecasts (forest 43))))
    (is (close-vector? [1 5] (map (:predict fit) [[2] [17]]) 0.1))
    (is (near? (+ 1 (/ 2.0 32)) (predict (boost 5) [0]) 1e-12))
    (is (close-vector? ys (forecasts (boost 25)) 1e-7))))

(deftest stacking-without-leakage
  (let [xs (mapv vector (range 12))
        ys (mapv #(+ 2 (* 3 %)) (range 12))
        memorizer (fn [x y] {:predict #(get (zipmap x y) % -1)})
        fit (t/fit-stacking xs ys {:folds 3 :learners [memorizer t/fit-ols]})]
    (is (every? #(= -1 (first %)) (:out-of-fold fit)))
    (is (close-vector? ys (map second (:out-of-fold fit)) 1e-11))
    (is (near? 47 (predict fit [15]) 1e-6))))

(deftest equilibrium-penalty
  (let [k [[3 -1] [-1 2]] f [1 3] u [1 2]]
    (is (close-vector? [1 2 1 3 0 0] (t/pgfe-features k u f) 1e-12))
    (is (zero? (t/pgfe-equilibrium-loss k u f u 100)))
    (is (near? 10.5 (t/pgfe-equilibrium-loss k [2 2] f u 2) 1e-12))))

;; 1.4

(deftest thermal-transport
  ;; Linear manufactured solution on a non-square grid with mixed flow signs.
  (let [exact (fn [x y] (+ 5 (* 3 x) (* -2 y)))
        opts {:nx 11 :ny 9 :height 2 :boundary exact :velocity [2 -1]
              :source (fn [_ _] 8.0) :tol 1e-11}
        {:keys [grid iterations converged?]} (t/solve-2d-thermal-field opts)]
    (is converged?)
    (is (< 1 iterations 300))
    (is (every? true? (for [j (range 9) i (range 11)]
                        (near? (exact (/ i 10.0) (/ j 4.0)) (get-in grid [j i]) 1e-9))))
    (is (false? (:converged? (t/solve-2d-thermal-field (assoc opts :max-iter 1)))))))

(deftest thermal-grid-convergence
  ;; T=x^4 has an O(dx^2) centered Laplacian truncation error.
  (let [error (fn [n]
                (let [answer (t/solve-2d-thermal-field
                              {:nx n :ny n :tol 1e-12
                               :source (fn [x _] (* -12.0 x x))
                               :boundary (fn [x _] (sq (sq x)))})
                      mid (quot n 2)]
                  (is (:converged? answer))
                  (abs (- (get-in answer [:grid mid mid]) 0.0625))))
        coarse (error 9) fine (error 17)]
    (is (< fine 0.001))
    (is (< 3.7 (/ coarse fine) 4.2))))

(deftest active-learning-weights
  (let [samples [[0 0] [3 2]]]
    (is (near? 9.0 (t/pgal-acquisition [3 4] 0.25 [3 4] samples [4 1 1.5]) 1e-12))
    (is (near? 0.25 (t/pgal-acquisition [3 2] 0.25 [0 0] samples) 1e-12))))

;; 1.5

(deftest modal-frequencies
  (let [roots [1.8751040687 4.6940911330 7.8547574382 10.9955407349]
        frequencies #(t/cantilever-modal-freqs 2e11 8e-6 8000 0.01 % 4)
        expected (map #(/ (* (sq %) (Math/sqrt 20000.0)) (* 8.0 Math/PI)) roots)]
    (is (close-vector? expected (frequencies 2.0) 1e-7))
    (is (close-vector? (frequencies 2.0) (map #(* 4 %) (frequencies 4.0)) 1e-10))))

(deftest real-dft-amplitudes
  (let [signal (mapv #(+ 1.5 (* 3 (Math/sin (/ (* Math/PI %) 2)))
                         (if (even? %) 0.75 -0.75)) (range 8))]
    (is (close-vector? [1.5 0 3 0 0.75] (t/dft-magnitude-spectrum signal) 1e-12)))
  (is (close-vector? [0.2 0.4 0.4] (t/dft-magnitude-spectrum [1 0 0 0 0]) 1e-12)))

(deftest convolution-and-recurrent-cells
  (is (close-vector? [2.5 0 3.5] (t/conv1d-relu [1 3 -2 1] [-1 1] 0.5) 1e-12))
  (let [gate (fn [x h b] {:W [[x h]] :b [b]})
        zero-gate (gate 0 0 0)
        log3 (Math/log 3.0)
        params {:i (gate 0 0 log3) :f zero-gate :o (gate 0 0 (- log3))
                :g (gate 1 -2 0)}
        {:keys [h c]} (t/lstm-step params [2] {:h [0.5] :c [0.2]})
        expected (+ 0.1 (* 0.75 (Math/tanh 1.0)))
        gru (t/gru-step {:r zero-gate :z (gate 0 0 log3) :g (gate 1 2 0)}
                        [0.5] [0.5])]
    (is (near? expected (first c) 1e-12))
    (is (near? (* 0.25 (Math/tanh expected)) (first h) 1e-12))
    (is (near? (+ 0.375 (* 0.25 (Math/tanh 1.0))) (first gru) 1e-12))))

;; 1.6

(deftest truss-fem
  (testing "Axial extension PL/EA, with reaction opposite the applied force"
    (let [truss {:nodes [[0 0] [2 0]] :members [[0 1 2e11 0.001]]
                 :loads [[0 0] [1000 0]] :fixed [[0 0] [0 1] [1 1]]}
          result (t/solve-2d-truss-fem truss)]
      (is (near? 1e-5 (get-in result [:displacements 1 0]) 1e-15))
      (is (near? 1000 (first (:axial-forces result)) 1e-10))
      (is (near? -1000 (get-in result [:reactions 0 0]) 1e-10))
      (is (thrown? IllegalArgumentException
                   (t/solve-2d-truss-fem (update truss :fixed pop))))))
  (testing "Two inclined struts share a vertical load at the apex"
    (let [truss {:nodes [[-1 0] [1 0] [0 1]] :members [[0 2 1000 1] [2 1 1000 1]]
                 :fixed [[0 0] [0 1] [1 0] [1 1]] :loads [[0 0] [0 0] [0 -10]]}
          {:keys [displacements axial-forces reactions]} (t/solve-2d-truss-fem truss)]
      (is (close-vector? [0 (* -0.01 (Math/sqrt 2.0))] (displacements 2) 1e-12))
      (is (close-vector? (repeat 2 (* -5 (Math/sqrt 2.0))) axial-forces 1e-10))
      (is (close-vector? [5 5 0] (map second reactions) 1e-10))
      (is (close-vector? [5 -5 0] (map first reactions) 1e-10)))))

(deftest truss-coupled-axes
  ;; The free stiffness block is [[1500 500] [500 500]].
  (let [result (t/solve-2d-truss-fem
                {:nodes [[0 1] [0 0] [1 1]]
                 :members [[0 2 1000 1] [1 2 1000 (Math/sqrt 2.0)]]
                 :fixed [[0 0] [0 1] [1 0] [1 1]] :loads [[0 0] [0 0] [0 -10]]})]
    (is (close-vector? [0.01 -0.03] (last (:displacements result)) 1e-12))
    (is (close-vector? [10 (* -10 (Math/sqrt 2.0))] (:axial-forces result) 1e-10))
    (is (close-vector? [0 0] (last (:reactions result)) 1e-10))))

(deftest graph-aggregation
  (let [step (fn [edges]
               (t/mpnn-layer [[1] [3] [7] [9]] edges 1
                             (fn [[x] [y] w] [(* w (- x y))])
                             (fn [state messages] (mapv + state messages))))
        edges [[0 1 2] [2 1 3] [1 2 0.5]]]
    (is (close-vector? [1 11 5 9] (map first (step edges)) 1e-12))
    (is (= (step edges) (step (reverse edges))))))

;; 1.7

(deftest bar-residual-convergence
  (let [u (fn [x] (* x (- 2.0 x)))]
    (is (near? 0 (t/pinn-bar-residual u 0.5 3 2 12 0.01) 1e-9)))
  (let [residual #(t/pinn-bar-residual (fn [x] (sq (sq x))) 0.5 1 1 -3 %)]
    (is (near? 0.02 (residual 0.1) 1e-12))
    (is (near? 4 (/ (residual 0.1) (residual 0.05)) 1e-9))))

(deftest identify-noisy-bar
  (let [obs (mapv (fn [x noise] [x (+ (* 5e-5 x) noise)])
                  [0.25 0.5 0.75 1.0] [1e-7 -1e-7 2e-7 -1e-7])
        opts {:initial-E 5e10 :force 1e4 :area 0.001}
        first-step (t/inverse-identify-E obs (assoc opts :max-iter 1))
        fit (t/inverse-identify-E obs opts)]
    (is (false? (:converged? first-step)))
    (is (:converged? fit))
    (is (< 1 (:iterations fit) 60))
    (is (< 0 (:mse fit) (* 1e-4 (:mse first-step))))
    (is (near? 2e11 (:E fit) 1e8))
    (is (near? (:E fit) (:E (t/inverse-identify-E obs (assoc opts :initial-E 9e11))) 100))))

;; 1.8

(deftest information-and-sensor-selection
  (let [rows [[3 0] [0 2] [1 0] [0 0.1]]
        design (t/fisher-d-optimality rows)
        selected (t/efi-sensor-placement rows 2)]
    (is (near? 40.1 (:determinant design) 1e-10))
    (is (near? (Math/log 40.1) (:log-determinant design) 1e-12))
    (is (= [3 2] (:removed selected)))
    (is (= [0 1] (:selected selected)))
    (is (close-vector? [1 1] (:scores selected) 1e-12))
    (is (near? 36 (:determinant (t/fisher-d-optimality (mapv rows (:selected selected)))) 1e-10)))
  (is (near? 9 (:determinant (t/fisher-d-optimality [[1 2] [2 1]])) 1e-12))
  (is (zero? (:determinant (t/fisher-d-optimality [[1 2] [2 4]]))))
  (is (thrown? IllegalArgumentException (t/efi-sensor-placement [[1 2] [2 4]] 2))))

(deftest fisher-spectrum
  (let [info (t/fisher-d-optimality [[1 1 0] [0 1 1] [1 0 0] [0 0 1]])
        delta (Math/sqrt 2.0)]
    (is (close-vector? [(- 2 delta) 2 (+ 2 delta)] (:eigenvalues info) 1e-12))
    (is (near? 4 (:determinant info) 1e-12))
    (is (near? (:determinant info) (reduce * (:eigenvalues info)) 1e-12))))

(deftest form-normal-limit-states
  (let [margin (fn [[r s]] (- r s))
        fit (t/form-reliability margin [25 10] [3 4])]
    (is (:converged? fit))
    (is (near? 3 (:beta fit) 1e-10))
    (is (near? 0.00134989803163 (:pf fit) 1e-12))
    (is (close-vector? [19.6 19.6] (:design-point fit) 1e-8)))
  (let [unsafe (t/form-reliability first [-1] [1])]
    (is (near? -1 (:beta unsafe) 1e-10))
    (is (near? 0.84134474606854 (:pf unsafe) 1e-12)))
  (let [curved (t/form-reliability (fn [[x]] (- 9 (sq x))) [1] [1])]
    (is (:converged? curved))
    (is (< 2 (:iterations curved) 15))
    (is (near? 2 (:beta curved) 1e-9))
    (is (near? 0.02275013194818 (:pf curved) 1e-12)))
  (is (near? 6.22096057427e-16 (:pf (t/form-reliability first [8] [1])) 1e-25)))
