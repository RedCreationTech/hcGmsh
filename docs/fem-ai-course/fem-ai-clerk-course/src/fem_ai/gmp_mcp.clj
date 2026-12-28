(ns fem-ai.gmp-mcp
  "Local GMP-ISE client and the immutable course measurements."
  (:require [cheshire.core :as json]
            [clojure.java.io :as io]
            [clojure.string :as str])
  (:import [java.net URI]
           [java.net.http HttpClient HttpRequest HttpRequest$BodyPublishers
            HttpResponse$BodyHandlers]
           [java.time Duration Instant]))

(defn mcp-url [] "http://127.0.0.1:18430")

(def ^:private timeout (Duration/ofSeconds 3))
(defonce ^:private client
  (delay (-> (HttpClient/newBuilder) (.connectTimeout timeout) .build)))

(defn- send-request [request]
  (.send ^HttpClient @client request (HttpResponse$BodyHandlers/ofString)))

(defn- request [path rpc session]
  (let [builder (-> (HttpRequest/newBuilder (URI/create (str (mcp-url) path)))
                    (.timeout timeout)
                    (.header "Accept" "application/json, text/event-stream"))]
    (when session (.header builder "Mcp-Session-Id" session))
    (when rpc
      (.header builder "Content-Type" "application/json")
      (.POST builder (HttpRequest$BodyPublishers/ofString (json/generate-string rpc))))
    (let [response (send-request (.build builder))
          status (.statusCode response)]
      (when-not (<= 200 status 299)
        (throw (ex-info (str "HTTP " status) {:status status})))
      {:session (.orElse (.firstValue (.headers response) "Mcp-Session-Id") nil)
       :body (json/parse-string (.body response) true)})))

(defn health []
  (let [info (try (:body (request "/healthz" nil nil))
                  (catch InterruptedException _ (.interrupt (Thread/currentThread)))
                  (catch Exception _ nil))
        online? (or (= "ok" (:status info)) (true? (:ok info)))]
    {:online? online?
     :gui-bridge-online? (and online? (true? (:gui_bridge_online info)))
     :server (or (:server info) "GMP-ISE")
     :status (if online? "ok" "offline")
     :checked-at (str (Instant/now))}))

;; The browser and JVM use the same wire format and viewport presets.
(def initialize-rpc
  {:jsonrpc "2.0" :id 1 :method "initialize"
   :params {:protocolVersion "2025-03-26" :capabilities {}
            :clientInfo {:name "fem-ai-clerk" :version "1.0"}}})

(defn tool-rpc [tool-name args-map]
  {:jsonrpc "2.0" :id 2 :method "tools/call"
   :params {:name tool-name :arguments (or args-map {})}})

(defn viewport-args [case-name field-name]
  {:view_preset (if (str/includes? (str case-name) "compression") 1 4)
   :array field-name
   :hud (str "课程对照 · " case-name)})

(defn- tool-result [{:keys [result error]}]
  (let [message (get-in result [:content 0 :text])
        data (or (:structuredContent result)
                 (when (string? message)
                   (try (json/parse-string message true) (catch Exception _ nil))))
        failed? (or error (nil? result) (:isError result)
                    (false? (:ok result)) (false? (:ok data)))]
    {:ok (not failed?) :result result
     :error (when failed? (or error (:error data) (:error result) message "MCP 调用失败"))}))

(defn call-tool [tool-name args-map]
  (try
    (let [{:keys [session body]} (request "/mcp" initialize-rpc nil)]
      (cond
        (:error body) {:ok false :error (:error body)}
        (str/blank? session) {:ok false :error "GMP-ISE 未返回 Mcp-Session-Id"}
        :else (tool-result (:body (request "/mcp" (tool-rpc tool-name args-map) session)))))
    (catch InterruptedException _
      (.interrupt (Thread/currentThread))
      {:ok false :offline? true :error "请求已中断"})
    (catch Exception e
      {:ok false :offline? (nil? (:status (ex-data e)))
       :error (or (not-empty (.getMessage e)) "无法连接本地 GMP-ISE")})))

(defn sync-viewport! [case-name field-name]
  (call-tool "control_gui_viewport" (viewport-args case-name field-name)))

(defonce ^:private bundle-cache (atom nil))

(defn load-bundle []
  (or @bundle-cache
      (locking bundle-cache
        (or @bundle-cache
            (let [path "data/project_real_fea_bundle.json"
                  source (or (io/resource path) (io/file "resources" path))]
              (with-open [reader (io/reader source :encoding "UTF-8")]
                (reset! bundle-cache (json/parse-stream reader true))))))))

(def ^:private specimens
  [{:key :tensile_q235_3d :title "Q235 钢单轴拉伸" :subtitle "三维标准拉伸试样"
    :material "Q235" :standard "GB/T 228.1" :mcp-case "q235_steel_tensile_3d"}
   {:key :biaxial_3d :title "十字板等双轴拉伸" :subtitle "双轴加载比 β = 1.0"
    :material "SS304" :standard "ISO 16842" :mcp-case "flagship_iso16842_3d"}
   {:key :thermal_3d :title "高温合金热力耦合" :subtitle "标距区 650 °C · 夹持端水冷"
    :material "GH4169" :standard "高温热力耦合工况" :mcp-case "flagship_gh4169_ht_3d"
    :mcp-field "Point: T"}
   {:key :mt20_notch :title "MT2.0 异形板" :subtitle "非对称双缺口与圆孔的应力集中"
    :material "SS304" :standard "MT2.0" :mcp-case "vb_mt20_stress_conc"}
   {:key :senb_fracture :title "SENB 三点弯曲" :subtitle "单边缺口梁裂尖场"
    :material "Al-6061-T6" :standard "ASTM E1820" :mcp-case "sinomach_senb_al6061"}
   {:key :compression_2d :title "圆柱试样单轴压缩" :subtitle "Φ20 × 30 mm · 压盘接触"
    :material "Q235" :standard "GB/T 7314" :mcp-case "vb_compression_concrete_2d"}])

(defn specimen-meta [k]
  (when-let [specimen (some #(when (= k (:key %)) %) specimens)]
    (merge {:mcp-field "vonmises_stress" :data (get (load-bundle) k)} specimen)))

(defn all-specimens []
  (mapv (comp specimen-meta :key) specimens))
