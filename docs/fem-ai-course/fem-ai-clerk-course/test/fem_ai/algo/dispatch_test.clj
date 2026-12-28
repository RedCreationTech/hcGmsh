(ns fem-ai.algo.dispatch-test
  (:require [cheshire.core :as json]
            [clojure.edn :as edn]
            [clojure.java.io :as io]
            [clojure.string :as str]
            [clojure.test :refer [deftest is testing]]
            [fem-ai.algo.dispatch :as dispatch]
            [fem-ai.algo.topic2 :as algo2]
            [nextjournal.clerk :as clerk]
            [user :as dev])
  (:import [com.sun.net.httpserver Headers HttpExchange]
           [java.io ByteArrayInputStream ByteArrayOutputStream]
           [java.net BindException URI]
           [java.nio.charset StandardCharsets]))

(def notebook-labs
  ;; Read only literal slider vectors. Loading notebook namespaces runs Clerk.
  (vec (for [file ["topic1_ai_fem.clj" "topic2_pinn_neural_ops.clj" "topic3_concrete_ml.clj"]
             [_ kernel sliders] (re-seq #"(?s):kernel\s+\"([a-z0-9_]+)\".*?:sliders\s+(\[\[.*?\]\])"
                                        (slurp (io/resource file) :encoding "UTF-8"))]
         [kernel (edn/read-string sliders)])))

(defn- column [sliders i]
  (mapv #(nth % i) sliders))

(defn- check-response [kernel response]
  (let [{:keys [ok engine fn-name elapsed-ms kpis result edn-preview]} response]
    (is (true? ok))
    (is (= kernel (:kernel response)))
    (is (= (str "JVM Clojure " (clojure-version)) engine))
    (is (str/starts-with? fn-name "fem-ai.algo.topic"))
    (is (some? (find-var (symbol fn-name))))
    (is (and (double? elapsed-ms) (Double/isFinite elapsed-ms) (<= 0 elapsed-ms)))
    (is (= 4 (count kpis) (count (distinct (map :k kpis)))))
    (doseq [{:keys [k v]} kpis]
      (is (and (string? k) (re-find #"\p{IsHan}" k)))
      (is (and (string? v) (not (str/blank? v))
               (not (re-find #"(?i)nan|inf|nil|null" v)))))
    (is (and (map? result) (seq result)))
    (is (every? #(and (number? %) (Double/isFinite (double %))) (flatten (vals result))))
    (is (<= (count edn-preview) 600))
    (is (= result (edn/read-string edn-preview)))))

(deftest notebook-slider-contract
  (is (= 20 (count notebook-labs) (count (distinct (map first notebook-labs)))))
  (doseq [[kernel sliders] notebook-labs]
    (testing kernel
      (let [run #(dispatch/compute-lab {:kernel kernel :params % :t 0.18})
            defaults (column sliders 4)
            preset (column sliders 5)
            a (run defaults)
            b (run preset)]
        (check-response kernel a)
        (check-response kernel b)
        (is (not= (:result a) (:result b)))
        (is (not= (:kpis a) (:kpis b)))
        (doseq [[i [label]] (map-indexed vector sliders)]
          (testing label
            (is (not= (:result a) (:result (run (assoc defaults i (preset i))))))))
        (doseq [i [1 2]]
          (check-response kernel (run (mapv double (column sliders i)))))))))

(deftest model-selectors
  (doseq [[kernel i] [["ml_surrogates" 3] ["shm_deep_learning" 2]
                      ["pde_fdm_fem_pinn" 1] ["dem_mdem_stress" 1]
                      ["concrete_reg_knn_svr" 2]]]
    (testing kernel
      (let [sliders (get (into {} notebook-labs) kernel)
            defaults (column sliders 4)
            models (range (inc (get-in sliders [i 2])))
            responses (mapv #(dispatch/compute-lab {:kernel kernel :params (assoc defaults i %)})
                            models)]
        (doseq [response responses] (check-response kernel response))
        (is (apply distinct? (map :result responses)))))))

(defn- expected-bloch [gates]
  (algo2/bloch-coords
   (reduce #(algo2/apply-gate %2 %1)
           (algo2/qubit-from-angles (Math/toRadians 90.0) (Math/toRadians 45.0)) gates)))

(deftest ordered-quantum-gates
  (let [run #(get-in (dispatch/compute-lab {:kernel "codex_quantum_bloch"
                                           :params [90 45 0.0] :gate-seq %})
                     [:result :bloch])]
    (is (= (expected-bloch []) (run [])))
    (is (not= (run []) (run ["H" "Z"])))
    (is (= (expected-bloch [algo2/gate-H algo2/gate-Z]) (run ["H" "Z"])))
    (is (= (expected-bloch [algo2/gate-X algo2/gate-Y]) (run ["X" "Y"])))))

;; Exercise the registered handler without reserving a port in the test JVM.
(defn- request [method path body]
  (let [out (ByteArrayOutputStream.)
        headers (Headers.)
        status (atom nil)
        exchange (proxy [HttpExchange] []
                   (getRequestMethod [] method)
                   (getRequestURI [] (URI/create path))
                   (getRequestBody [] (ByteArrayInputStream. (.getBytes ^String body StandardCharsets/UTF_8)))
                   (getResponseHeaders [] headers)
                   (sendResponseHeaders [code _] (reset! status code))
                   (getResponseBody [] out)
                   (close [] nil))]
    (#'dispatch/handle! exchange)
    (is (= "*" (.getFirst headers "Access-Control-Allow-Origin")))
    (is (= "Content-Type" (.getFirst headers "Access-Control-Allow-Headers")))
    (is (= "GET, POST, OPTIONS" (.getFirst headers "Access-Control-Allow-Methods")))
    [@status (when (pos? (.size out)) (json/parse-string (.toString out "UTF-8") true))]))

(deftest http-lab-roundtrip
  (doseq [[kernel sliders] notebook-labs]
    (testing kernel
      (let [input {:kernel kernel :params (column sliders 5) :t 0.73}
            [status body] (request "POST" "/eval-lab" (json/generate-string input))]
        (is (= 200 status))
        (check-response kernel body)
        (is (= (:result (dispatch/compute-lab input)) (:result body)))))))

(deftest http-contract
  (is (= [204 nil] (request "OPTIONS" "/eval-lab" "")))
  (is (= [200 {:ok true :engine (str "JVM Clojure " (clojure-version)) :kernels 20}]
         (request "GET" "/healthz" "")))
  (let [[status body] (request "POST" "/eval-lab"
                               (json/generate-string {:kernel "codex_quantum_bloch"
                                                      :params [90 45 0] :t 0.5 :gate_seq ["H" "Z"]}))]
    (is (= 200 status))
    (check-response "codex_quantum_bloch" body)
    (is (= (expected-bloch [algo2/gate-H algo2/gate-Z]) (get-in body [:result :bloch]))))
  (doseq [[status method path body]
          [[404 "GET" "/missing" ""]
           [405 "GET" "/eval-lab" ""]
           [400 "POST" "/eval-lab" "{"]
           [400 "POST" "/eval-lab" "{}"]
           [400 "POST" "/eval-lab" "{\"kernel\":\"ml_surrogates\",\"params\":[999999,0,0.2,0]}"]
           [400 "POST" "/eval-lab" "{\"kernel\":\"codex_quantum_bloch\",\"params\":[0,0,0],\"gate_seq\":[\"Q\"]}"]
           [413 "POST" "/eval-lab" (apply str (repeat 16385 " "))]]]
    (let [[actual response] (request method path body)]
      (is (= status actual))
      (is (false? (:ok response))))))

(deftest clerk-lifecycle
  (let [events (atom [])]
    (with-redefs [clerk/serve! (fn [opts] (swap! events conj (:port opts)) :started)
                  dispatch/start-compute-server! (fn [] (swap! events conj :compute-start))
                  clerk/halt! (fn [] (swap! events conj :clerk-stop))
                  dispatch/stop-compute-server! (fn [] (swap! events conj :compute-stop))]
      (is (= :started (dev/start-clerk! {:port 7788})))
      (dev/stop-clerk!)
      (is (= [7788 :compute-start :clerk-stop :compute-stop] @events))
      (with-redefs [dispatch/start-compute-server! (fn [] (throw (BindException.)))]
        (binding [*err* (java.io.StringWriter.)]
          (is (= :started (dev/start-clerk!)))
          (is (str/includes? (str *err*) (dispatch/compute-url)))))
      (with-redefs [clerk/halt! (fn [] (throw (IllegalStateException.)))]
        (is (thrown? IllegalStateException (dev/stop-clerk!)))
        (is (= :compute-stop (peek @events)))))))
