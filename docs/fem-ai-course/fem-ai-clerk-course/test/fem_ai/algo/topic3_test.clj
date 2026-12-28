(ns fem-ai.algo.topic3-test
  (:require [clojure.test :refer [deftest is testing]]
            [fem-ai.algo.topic3 :as t]))

(defn- close? [a b] (< (abs (- a b)) 1e-9))

(defn- predictions [model rows] (mapv (:predict model) rows))

;; 3.1

(deftest normalized-strength-laws
  (let [strength (t/abrams-bolomey-fc 0.45 28)]
    (doseq [law [:abrams :bolomey]]
      (is (close? 45 (law strength)))
      (is (< (law (t/abrams-bolomey-fc 0.45 7)) (law strength)
             (law (t/abrams-bolomey-fc 0.45 90))))
      (is (> (law (t/abrams-bolomey-fc 0.35 28)) (law strength)
             (law (t/abrams-bolomey-fc 0.6 28))))))
  (let [{:keys [abrams bolomey]} (t/abrams-bolomey-fc 0.4 28 0.5 30)]
    (is (close? abrams (* 30 (Math/pow 8 0.1))))
    (is (close? bolomey 40)))
  (is (thrown? IllegalArgumentException (t/abrams-bolomey-fc 0.4 0))))

(deftest training-only-standardization
  (let [{:keys [x means scales transform]} (t/standardize-features [[1 7] [5 7]])]
    (is (= [3.0 7.0] means))
    (is (= [2.0 1.0] scales))
    (is (= [[-1.0 0.0] [1.0 0.0]] x))
    (is (= [2.0 1.0] (transform [7 8])))
    (is (thrown? IllegalArgumentException (transform [2]))))
  (is (thrown? IllegalArgumentException (t/standardize-features [[0] [1 2]]))))

(deftest regularization-path
  ;; Orthogonal, unit-variance columns, one constant and a nonzero intercept.
  (let [x [[-1 -1 7] [-1 1 7] [1 -1 7] [1 1 7]]
        y (mapv (fn [[a b]] (+ 12 (* -3 a) (* 0.2 b))) x)
        ols (t/fit-ridge x y 0)
        ridge (t/fit-ridge x y 1)
        lasso (t/fit-lasso-cd x y 1)
        elastic (t/fit-elastic-net-cd x y 1 0.5)]
    (doseq [[model expected] [[ols [-3 0.2 0]] [ridge [-1.5 0.1 0]]
                              [lasso [-2 0 0]] [elastic [(/ -2.5 1.5) 0 0]]]]
      (is (:converged? model))
      (is (close? 12 (:intercept model)))
      (is (every? true? (map close? expected (:weights model)))))
    (is (< (count (remove zero? (:weights lasso))) (count (remove zero? (:weights ols)))))
    (is (every? true? (map close? y (predictions ols x))))
    (is (= (:weights ridge) (:weights (t/fit-elastic-net-cd x y 1 0))))
    (is (= (:weights lasso) (:weights (t/fit-elastic-net-cd x y 1 1)))))
  (testing "Correlated columns require repeated residual updates"
    (let [x [[0 0] [1 0] [2 1] [3 2] [4 2]]
          model (t/fit-lasso-cd x [3 5 6 7 9] 0.0 {:tol 1e-12})]
      (is (> (:iterations model) 2))
      (is (close? 2 (first (:weights model))))
      (is (close? -1 (second (:weights model))))))
  (is (thrown? IllegalArgumentException (t/fit-ridge [[1]] [1] -1))))

(deftest neighbors-and-regression-scores
  (is (close? 15 (t/predict-knn [[0 1] [1 2] [0 10]] [10 20 100] [0 2] 2)))
  (is (thrown? IllegalArgumentException (t/predict-knn [[0]] [1] [0] 2)))
  (let [{:keys [r2 rmse mae]} (t/regression-metrics [1 2 3] [1 2 4])]
    (is (close? 0.5 r2))
    (is (close? (Math/sqrt (/ 1.0 3)) rmse))
    (is (close? (/ 1.0 3) mae)))
  (is (= {:r2 1.0 :rmse 0.0 :mae 0.0} (t/regression-metrics [2 2] [2 2])))
  (is (zero? (:r2 (t/regression-metrics [2 2] [1 1]))))
  (is (thrown? IllegalArgumentException (t/regression-metrics [1 2] [1]))))

(deftest epsilon-svr
  (testing "Interior coefficients put support vectors on the epsilon tube"
    (let [x [[0] [1]]
          model (t/fit-svr-rbf x [1 5] {:epsilon 0.25 :gamma (Math/log 2.0)})]
      (is (every? true? (map close? [-3.5 3.5] (:coefficients model))))
      (is (close? 1.25 (t/predict-svr-rbf model [0])))
      (is (close? 4.75 (t/predict-svr-rbf model [1])))))
  (testing "Wide tube and box constraints"
    (let [flat (t/fit-svr-rbf [[0] [1]] [4 5] {:epsilon 1})
          bounded (t/fit-svr-rbf [[0] [1]] [0 10] {:c 0.1})]
      (is (empty? (:support-vectors flat)))
      (is (close? 4.5 ((:predict flat) [10])))
      (is (= [-0.1 0.1] (:coefficients bounded)))))
  (testing "Nonlinear fit, duplicate rows and zero-sum dual feasibility"
    (let [x [[-2] [-1] [0] [0] [1] [2]]
          y [4 1 0 0 1 4]
          model (t/fit-svr-rbf x y {:epsilon 0.01})]
      (is (:converged? model))
      (is (close? 0 (reduce + (:coefficients model))))
      (is (< (:rmse (t/regression-metrics y (predictions model x))) 0.011)))))

;; 3.2

(deftest recycled-aggregate-fractions
  (is (close? 50 (t/rac-strength-model 50 0 0.08)))
  (is (close? 44 (t/rac-strength-model 50 0.5)))
  (is (close? 39 (t/rac-strength-model 50 1)))
  (is (< (t/rac-strength-model 50 1 0.08) (t/rac-strength-model 50 1 0.03) 39))
  (is (thrown? IllegalArgumentException (t/rac-strength-model 50 50))))

(deftest bootstrap-trees
  (let [x (mapv vector (range 10))
        y [0 0 0 0 0 10 10 10 10 10]
        fit #(t/fit-bagging-ensemble x y {:seed % :n-trees 20})
        model (fit 127)
        trees (:trees model)
        votes (mapv (fn [row] (mapv #(% row) trees)) x)]
    (is (= 20 (count trees)))
    (is (some #(> (count (distinct %)) 1) votes))
    (is (= (mapv #(/ (reduce + %) 20) votes) (predictions model x)))
    (is (= (predictions model x) (predictions (fit 127) x)))
    (is (not= (predictions model x) (predictions (fit 128) x)))
    (is (< (:rmse (t/regression-metrics y (predictions model x))) 2))))

(deftest sequential-residual-boosting
  (let [x [[0] [0] [1] [1]]
        y [2 2 10 10]
        fit #(t/fit-gbdt-ensemble x y {:learning-rate 0.5 :n-trees %})
        model (fit 2)]
    (is (= [6.0 6.0] (predictions (fit 0) [[0] [1]])))
    (is (= [4.0 8.0] (predictions (fit 1) [[0] [1]])))
    (is (= [3.0 9.0] (predictions model [[0] [1]])))
    (is (= [4.0 2.0] (mapv #(% [1]) (:trees model)))))
  (testing "Adjacent floating-point values still produce two nonempty leaves"
    (let [x [[1.0000000000000002] [1.0000000000000004]]
          fit (t/fit-gbdt-ensemble x [0 1] {:n-trees 1 :learning-rate 1})]
      (is (= [0.0 1.0] (predictions fit x)))))
  (testing "A second split captures the middle plateau"
    (let [x [[0] [1] [2] [3]]
          model (t/fit-gbdt-ensemble x [2 6 6 2] {:max-depth 2 :n-trees 1 :learning-rate 1})]
      (is (= [2.0 6.0 6.0 2.0] (predictions model x))))))

(deftest stacking-calibration
  (let [x [[-1 -1] [-1 1] [1 -1] [1 1]]
        y [9 5 15 11]
        model (t/fit-stacking-meta [first {:predict second}] x y 1.0)
        meta-fit (t/fit-stacking-meta x y 1.0)]
    (is (= [1.5 -1.0] (:weights model)))
    (is (= (:weights meta-fit) (:weights model)))
    (is (close? 12 ((:predict model) [2 1])))))

;; 3.3

(deftest sonreb-and-dense-network
  (is (close? 37 (t/sonreb-fc 4.1 38)))
  (is (< (t/sonreb-fc 3.9 38) 37 (t/sonreb-fc 4.1 40)))
  (is (< (t/sonreb-fc 4.1 38 0.6 7) 37))
  (let [model {:w1 [[1 2] [-2 1]] :b1 [-1 1] :w2 [2 3] :b2 4}]
    (is (close? 10 (t/mlp-predict model [2 1])))
    (is (close? (+ 4 (* 2 (Math/tanh 3)) (* 3 (Math/tanh -2)))
                (t/mlp-predict (assoc model :activation :tanh) [2 1])))
    (is (thrown? IllegalArgumentException (t/mlp-predict model [2])))))

(deftest exact-coalition-attribution
  (testing "Joint background, interaction and an irrelevant feature"
    (let [f (fn [[a b _]] (* a b))
          x [3 4 99]
          {:keys [base-value values]} (t/exact-shap-values f x [[1 2 3] [2 1 4]])]
      (is (close? 2 base-value))
      (is (every? true? (map close? [4.25 5.75 0] values)))
      (is (close? (- (f x) base-value) (reduce + values)))))
  (testing "Symmetry of a pure four-way interaction"
    (let [result (t/exact-shap-values #(reduce * %) [1 1 1 1] [[0 0 0 0]])]
      (is (every? #(close? 0.25 %) (:values result)))))
  (testing "Efficiency on nonlinear strength predictions"
    (let [f #(apply t/sonreb-fc %)
          x [4.4 41 0.45 60]
          bg [[3.7 32 0.55 14] [4.1 38 0.48 28] [4.2 35 0.51 35]]
          {:keys [base-value values]} (t/exact-shap-values f x bg)]
      (is (close? base-value (/ (reduce + (map f bg)) 3)))
      (is (< (abs (- (reduce + values) (- (f x) base-value))) 1e-9)))))

(deftest parzen-likelihood-ratio
  (let [trials (mapv (fn [x loss] {:params {:x x} :loss loss})
                     [0.2 0.8 0.19 0.21 0.20 0.20] (range 6))
        candidates [{:x 0.2} {:x 0.95}]]
    ;; The good density alone favors 0.2, but bad trials cluster there too.
    (is (= {:x 0.95} (t/tpe-suggest (reverse trials) candidates 0.3)))
    (is (= {:x 0.2} (t/tpe-suggest trials candidates 0.1))))
  (is (= {:x 1} (t/tpe-suggest [{:params {:x 1.0} :loss 0}
                                {:params {:x 1} :loss 1}] [{:x 1}])))
  (let [trials [{:params {:branch 0} :loss 5}
                {:params {:branch 1 :depth 4} :loss 0}
                {:params {:branch 1 :depth 8} :loss 4}]]
    (is (= {:branch 1 :depth 4}
           (t/tpe-suggest trials [{:branch 0} {:branch 1 :depth 4} {:branch 1 :depth 8}])))))

;; 3.4

(deftest radar-time-and-echo-detection
  (let [time-at #(t/gpr-hyperbola-time % 2 3 0.1)]
    (is (close? 60 (time-at 2)))
    (is (close? 100 (time-at 6)))
    (is (< (time-at 2) (time-at 3)))
    (is (close? (time-at -2) (time-at 6))))
  (is (= [2 5] (t/conv1d-detect-peaks [0 0 4 0 0 2 0 0] [-1 2 -1])))
  (is (= [2] (t/conv1d-detect-peaks [0 0 4 0 0 2 0 0] [-1 2 -1] 4)))
  (is (= [0 4] (t/conv1d-detect-peaks [1 1 -3 0 2] [1])))
  (is (empty? (t/conv1d-detect-peaks [-1 -2 -3] [1]))))

(deftest valid-image-convolution-and-gradients
  (let [image [[1 2 3 4] [5 6 7 8] [9 10 11 12]]]
    (is (= [[-5.0 -5.0 -5.0] [-5.0 -5.0 -5.0]]
           (t/conv2d-valid image [[1 0] [0 -1]])))
    (is (= [[6.0 9.0] [18.0 21.0] [30.0 33.0]]
           (t/conv2d-valid image [[1 1 1]]))))
  (let [channels [[[1 2] [3 4]] [[3 2] [1 10]]]
        gradients [[[0 2] [2 4]] [[0 -2] [-2 0]]]
        heat [[0.0 2.0] [5.0 0.0]]]
    (is (= heat (t/grad-cam-2d channels gradients)))
    (is (= heat (t/grad-cam-2d channels [2 -1])))
    (is (thrown? IllegalArgumentException (t/grad-cam-2d channels [2])))))

(deftest adiabatic-lstm
  (testing "Half-open sigmoid gates with a recurrent candidate"
    (let [opts {:forget [0 0 0] :input [0 0 0] :output [0 0 0]
                :candidate [0 1 1] :readout 1 :tau 2 :dt 1}
          [start first-t second-t] (t/hydration-lstm-rollout 20 40 2 opts)
          c1 (* 0.5 (Math/tanh 1))
          h1 (* 0.5 (Math/tanh c1))
          c2 (+ (* 0.5 c1) (* 0.5 (Math/tanh (+ 1 h1))))
          h2 (* 0.5 (Math/tanh c2))
          factor #(Math/exp (* -0.5 (Math/exp %)))]
      (is (close? 20 start))
      (is (close? (- 60 (* 40 (factor h1))) first-t))
      (is (close? (- 60 (* 40 (factor h1) (factor h2))) second-t))))
  (let [temps (t/hydration-lstm-rollout 18 42 240)]
    (is (= 241 (count temps)))
    (is (apply <= temps))
    (is (< 59.99 (last temps) 60)))
  (is (close? (- 60 (* 40 (Math/exp -1)))
              (last (t/hydration-lstm-rollout 20 40 24 {:readout 0}))))
  (is (= [18.0] (t/hydration-lstm-rollout 18 42 0))))

;; 3.5

(deftest isotropic-speeds
  (let [{:keys [vp vs]} (t/elastic-wave-speeds 30e9 0.25 2400)]
    (is (> vp vs 0))
    (is (close? (Math/sqrt 15e6) vp))
    (is (close? (Math/sqrt 5e6) vs)))
  (is (thrown? IllegalArgumentException (t/elastic-wave-speeds 30e9 0.5 2400))))

(defn- grid [size value] (vec (repeat size (vec (repeat size value)))))

(deftest heterogeneous-wave-stencil
  (let [pulse (assoc-in (grid 7 0.0) [3 3] 1.0)
        velocity (-> (grid 7 1.0) (assoc-in [3 2] 0.0) (assoc-in [3 4] 0.5))
        step (t/fdtd-wave-2d-step pulse pulse velocity 0.5 1)]
    (is (zero? (get-in step [3 3])))
    (is (zero? (get-in step [3 2])))
    (is (close? 0.0625 (get-in step [3 4])))
    (is (close? 0.25 (get-in step [2 3])))
    (is (= (get-in step [2 3]) (get-in step [4 3])))
    (is (= step (t/fdtd-wave-2d-step pulse (assoc-in pulse [3 2] 10) velocity 0.5 1)))
    (is (thrown? IllegalArgumentException
                 (t/fdtd-wave-2d-step pulse pulse (assoc-in velocity [1 1] 2) 0.5 1)))))

(deftest stable-wave-rollout
  (let [pulse (assoc-in (grid 17 0.0) [8 8] 1.0)
        advance (fn [[prev curr]] [curr (t/fdtd-wave-2d-step prev curr 1 0.6 1)])
        frames (map second (take 151 (iterate advance [pulse pulse])))
        peak (fn [frame] (apply max (map abs (mapcat identity frame))))]
    (is (every? #(< (peak %) 2.0) frames))
    (is (pos? (peak (last frames))))
    (is (every? zero? (first (last frames))))
    (is (every? zero? (map last (last frames))))
    (is (thrown? IllegalArgumentException (t/fdtd-wave-2d-step pulse pulse 1 0.71 1)))))

(deftest wave-equation-residuals
  (is (zero? (t/wave-pinn-residual 20 2 3 2)))
  (is (close? 5 (t/wave-pinn-residual 15 2 3 2)))
  (let [u (fn [x y time] (+ (* x x) (* 2 y y) (* 12 time time)))]
    (is (close? 0 (t/wave-pinn-residual u 1 2 3 2 0.25 0.125)))
    (is (close? 18 (t/wave-pinn-residual u 1 2 3 1 0.25 0.125)))))
