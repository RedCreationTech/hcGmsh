(ns fem-ai.viewers
  "Clerk-native course components. The navigation block supplies the shared stylesheet."
  (:require [cheshire.core :as json]
            [clojure.java.io :as io]

            [fem-ai.gmp-mcp :as gmp]
            [nextjournal.clerk :as clerk]
            [nextjournal.clerk.paths :as paths]))

(defn- wide [render-fn data]
  (clerk/with-viewer {:transform-fn clerk/mark-presented :render-fn render-fn}
    {::clerk/width :wide} data))

(def ^:private styles
  ".fem {--ink:#101f32;--teal:#086963;--line:#d9e0da;--paper:#faf9f4;
    color:var(--ink);font:15px/1.7 system-ui,'PingFang SC','Microsoft YaHei',sans-serif;
    font-variant-numeric:tabular-nums;overflow-wrap:anywhere;accent-color:var(--teal)}
  .fem * {box-sizing:border-box}
  .fem :is(h1,h2,h3,p,pre) {margin:0;color:inherit}
  .fem :is(h1,h2,h3) {font-weight:700;line-height:1.35;letter-spacing:.01em}
  .fem h1 {font-size:clamp(26px,4vw,44px)}
  .fem h2 {font-size:clamp(19px,2.6vw,26px)}
  .fem :is(button,a,summary) {cursor:pointer;font-family:inherit}
  .fem :is(button,a) {display:inline-flex;align-items:center;justify-content:center;gap:6px;
    background:white;border:1px solid var(--line);color:var(--teal);text-decoration:none;
    font-size:14px;font-weight:600;line-height:1.5;padding:7px 13px;border-radius:9px;transition:background .15s}
  .fem :is(button,a):hover {border-color:var(--teal);background:#e2f1ed}
  .fem :is(button,a):focus-visible,.fem summary:focus-visible {outline:3px solid #dd963b;outline-offset:2px}
  .fem :is(button,a).primary {background:var(--teal);color:white;border-color:var(--teal)}
  .fem button.primary:hover {background:#074e4a}
  .fem button:disabled {opacity:.65;cursor:wait}
  .fem.panel,.fem.nav {border:1px solid var(--line);border-radius:18px;background:var(--paper);
    box-shadow:0 6px 22px #101f3209;padding:clamp(15px,3vw,30px)}
  .fem .row,.fem.nav {display:flex;align-items:center;gap:9px;flex-wrap:wrap}
  .fem .spread {justify-content:space-between}
  .fem .stack,.fem.stack {display:grid;grid-template-columns:minmax(0,1fr);gap:16px}
  .fem .eyebrow {font-size:12px;letter-spacing:.12em;color:var(--teal);font-weight:750}
  .fem .muted {color:#526473;font-size:13px}
  .fem .chip {display:inline-block;font-size:13px;padding:4px 11px;border-radius:20px;background:#e2efeb;color:#095951}
  .fem .box {background:white;border-radius:12px;border:1px solid var(--line);padding:14px;min-width:0}
  .fem .grid {display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}
  .fem .metrics {grid-template-columns:repeat(4,minmax(0,1fr))}
  .fem .metrics b {display:block;font-size:clamp(16px,2vw,21px);line-height:1.45;color:var(--teal)}
  .fem .metrics small {font-size:12px;color:#516676}
  .fem .formula {min-width:0;overflow-x:auto;overscroll-behavior-x:contain;
    border-left:4px solid #c38738;border-radius:6px 12px 12px 6px;background:#f6efdf;
    font-size:clamp(15px,1.8vw,18px);text-align:center;overflow-wrap:normal}
  .fem .formula > span {display:block;width:max-content;min-width:100%;padding:18px 20px}
  .fem .formula .katex-display {margin:0;overflow:visible}
  .fem .formula .katex {font-size:1.14em;white-space:nowrap}
  .fem .provenance {display:grid;grid-template-columns:minmax(0,1fr);gap:7px;font-size:13px}
  .fem .provenance strong {background:#dff4e7;color:#105d39;border-radius:9px;padding:5px 10px}
  .fem .provenance pre {overflow:auto;max-height:14rem;padding:12px;border-radius:9px;
    background:#eef3ef;color:#193b33;font:12px/1.6 ui-monospace,monospace;white-space:pre-wrap}
  .fem details summary {color:var(--teal);font-weight:650}
  .fem details[open] summary {margin-bottom:12px}
  .fem input[type=range] {cursor:pointer;width:100%;min-width:0;display:block;margin:8px 0}
  .fem .source {background:var(--ink);color:#dbf4ee;border-radius:12px;padding:14px}
  .fem .source pre {background:transparent;overflow:auto;max-height:420px;font:13px/1.7 ui-monospace,monospace;padding:0}
  .fem .source code {background:none;color:inherit;font:inherit}
  .fem.hero {background:linear-gradient(120deg,#101f32,#124841);color:#faf9f4}
  .fem.hero .eyebrow,.fem.hero .metrics b {color:#91ead4}
  .fem.hero .box {border-color:#ffffff29;background:#ffffff0a}
  .fem.hero .metrics small {color:#d7e7e4}
  .fem.nav {position:sticky;top:0;z-index:10;padding:9px;gap:5px;border-radius:13px}
  .fem.nav a {border:0;background:transparent;padding:7px 10px;white-space:nowrap}
  .fem.nav a.primary {background:var(--teal);color:white;border-color:var(--teal)}
  .fem.nav a.primary:hover {background:#074e4a;color:white}
  .fem.nav button {margin-left:auto;font-size:12px;white-space:nowrap}
  .notebook-viewer > :has(.fem.nav) {position:sticky;top:6px;z-index:20}
  .notebook-viewer > :has(.fem-loader:empty) {display:none}
  .fem .vtk {padding:0;overflow:hidden;cursor:zoom-in;width:100%;height:100%;background:#101f32}
  .fem .vtk img {width:100%;margin:0;object-fit:contain}
  .fem dialog {padding:0;border:0;margin:auto;background:transparent;max-width:96vw;max-height:96vh}
  .fem dialog::backdrop {background:#071321ed}
  .fem dialog img {margin:0;max-height:85vh;max-width:94vw;object-fit:contain;cursor:zoom-out}
  .fem button.right {color:#065b4e;background:#dcf3e8;border-color:#238269}
  .fem button.wrong {color:#923c25;background:#ffede6;border-color:#cd7956}
  @media(max-width:720px){
    .fem .grid {grid-template-columns:minmax(0,1fr)}
    .fem .metrics {grid-template-columns:repeat(2,minmax(0,1fr));gap:7px}
    .fem .box {padding:10px}
    .fem.nav {flex-wrap:nowrap;overflow-x:auto}
    .fem.nav a {padding:6px;font-size:13px}
  }")

(def ^:private pages
  [[:index "课程首页" "notebooks/index.clj"]
   [:topic1 "专题一 · AI 与 FEM" "notebooks/topic1_ai_fem.clj"]
   [:topic2 "专题二 · PINN" "notebooks/topic2_pinn_neural_ops.clj"]
   [:topic3 "专题三 · 混凝土" "notebooks/topic3_concrete_ml.clj"]
   [:workbench "GMP-ISE 工作台" "notebooks/lab_gmp_live_workbench.clj"]])

(defn- page-url [path]
  ;; The static router appends .edn and maps the configured index to the root.
  (let [{:keys [package index]} paths/*build-opts*]
    (clerk/doc-url
     (if package
       (if (= path index) "" (paths/drop-extension path))
       path))))

(defn course-nav [active-key]
  (wide
   '(fn [{:keys [links css url]}]
      (let [status (reagent.core/atom :checking)
            interval (atom nil)
            busy (atom false)
            check (fn []
                    (when (and (not @busy) (not (.-hidden js/document)))
                      (reset! busy true)
                      (-> (js/fetch url (clj->js {:cache "no-store" :signal (js/AbortSignal.timeout 3000)}))
                          (.then (fn [r] (if (.-ok r) (.json r) (throw (js/Error.)))))
                          (.then (fn [info]
                                   (reset! status
                                           (cond
                                             (not (or (= "ok" (.-status info)) (.-ok info))) :offline
                                             (.-gui_bridge_online info) :desktop
                                             :else :online))))
                          (.catch (fn [_] (reset! status :offline)))
                          (.finally (fn [] (reset! busy false))))))]
        [(reagent.core/create-class
          {:component-did-mount (fn [_]
                                  (check)
                                  (reset! interval (js/setInterval check 20000))
                                  (.addEventListener js/document "visibilitychange" check))
           :component-will-unmount (fn [_]
                                     (js/clearInterval @interval)
                                     (.removeEventListener js/document "visibilitychange" check))
           :reagent-render
           (fn []
             [:nav.fem.nav.not-prose {:aria-label "课程导航"}
              [:style css]
              (for [[label href active?] links]
                [:a {:key href :href href :class (when active? "primary")
                     :aria-current (when active? "page")} label])
              [:button {:on-click check :title "点击重新检测本机连接" :aria-live "polite"
                        :style {:color (if (= :offline @status) "#87591c" "#086963")}}
               (case @status
                 :desktop "● GMP-ISE 桌面在线"
                 :online "● MCP 在线"
                 :offline "○ 离线阅读"
                 "检测连接…")]])})]))
   {:links (mapv (fn [[k label path]] [label (page-url path) (= k active-key)]) pages)
    :css styles :url (str (gmp/mcp-url) "/healthz")}))

(defn hero-banner [{:keys [badge title subtitle stats]}]
  (clerk/html {::clerk/width :wide}
              [:header.fem.panel.stack.hero.not-prose
               [:div.eyebrow badge] [:h1 title] [:p subtitle]
               (into [:div.grid.metrics]
                     (for [{:keys [label value]} stats]
                       [:div.box [:small label] [:b value]]))]))

(defn callout [kind title body]
  (let [[label color] (get {:physics ["物理直觉" "#315b86"] :tip ["学习提示" "#086963"]
                            :gmp ["GMP-ISE" "#086963"] :warning ["注意" "#a94a22"]}
                           kind ["提示" "#086963"])]
    (clerk/html {::clerk/width :wide}
                [:aside.fem.panel.not-prose {:style {:border-left (str "4px solid " color)}}
                 [:div.eyebrow {:style {:color color}} label]
                 [:h3 {:style {:margin "5px 0"}} title] [:div body]])))

(defn- ensure-vl-width [spec default-w]
  (cond
    (:hconcat spec) (update spec :hconcat (fn [xs] (mapv #(ensure-vl-width % 340) xs)))
    (:vconcat spec) (update spec :vconcat (fn [xs] (mapv #(ensure-vl-width % default-w) xs)))
    (:concat spec)  (update spec :concat  (fn [xs] (mapv #(ensure-vl-width % 340) xs)))
    (:facet spec)   (update spec :spec #(ensure-vl-width % 340))
    (:repeat spec)  (update spec :spec #(ensure-vl-width % 340))
    (or (nil? (:width spec)) (= "container" (:width spec))) (assoc spec :width default-w)
    :else spec))

(defn vl-chart [spec]
  (clerk/vl {::clerk/width :wide}
            (-> (ensure-vl-width spec 740)
                (merge {:background "transparent"})
                (dissoc :autosize)
                (update :config #(merge {:font "system-ui, PingFang SC, sans-serif"
                                         :view {:stroke nil}
                                         :axis {:gridColor "#d9e0da" :labelFontSize 12 :titleFontSize 13}}
                                        %)))))

(defn quiz-card [opts]
  (wide
   '(fn [{:keys [id title question options answer-idx explanation]}]
      (let [choice (reagent.core/atom nil)]
        (fn []
          [:section.fem.panel.stack.not-prose {:id id}
           [:div.eyebrow title] [:h3 question]
           (into [:div.stack]
                 (map-indexed
                  (fn [i option]
                    (let [selected? (= i @choice)
                          correct? (and (some? @choice) (= i answer-idx))]
                      [:button {:on-click #(reset! choice i) :aria-pressed selected?
                                :style {:justify-content "flex-start" :text-align "left" :padding "12px"}
                                :class (cond correct? "right" selected? "wrong")}
                       (cond correct? "✓ " selected? "✗ " :else "") option]))
                  options))
           (when (some? @choice)
             [:div.box {:role "status"}
              [:b (if (= @choice answer-idx) "回答正确" "再想一想，绿色标记是正确选项。")]
              [:p explanation]])])))
   opts))

(defn load-kernel-runtime! [topics]
  (let [compact (update-vals (gmp/load-bundle) #(dissoc % :img :output_csv_path))
        scripts (mapv (fn [topic]
                        (when-not (#{1 2 3} topic)
                          (throw (ex-info "未知实验专题" {:topic topic})))
                        (let [file (str "public/js/kernels_topic" topic ".js")]
                          [topic (slurp (or (io/resource file) (io/file "resources" file))
                                        :encoding "UTF-8")]))
                      (distinct topics))]
    (wide
     '(fn [{:keys [scripts bundle]}]
        (let [error (reagent.core/atom nil)]
          [(reagent.core/create-class
            {:component-did-mount
             (fn [_]
               (let [loaded (or (.-__FEM_AI_LOADED__ js/window) (js-obj))]
                 (set! (.-__FEM_AI_LOADED__ js/window) loaded)
                 (when-not (.-REAL_FEA js/window)
                   (set! (.-REAL_FEA js/window) (js/JSON.parse bundle)))
                 (doseq [[topic src] scripts]
                   (when-not (aget loaded topic)
                     (try
                       ((js/Function. src))
                       (aset loaded topic true)
                       (catch :default e
                         (reset! error (str "专题 " topic " 加载失败 · " (.-message e)))))))
                 (.dispatchEvent js/window (js/CustomEvent. "fem-ai-kernels-ready"))))
             :reagent-render (fn [] [:div.fem-loader {:role "alert" :hidden (nil? @error)} @error])})]))
     {:scripts scripts :bundle (json/generate-string compact)})))

(defn interactive-lab [opts]
  (wide
   '(fn [{:keys [id day title lead kernel animated? quantum-gates?
                 formula guide syllabus sliders code code-lang
                 defaults start-t initial-clj compute-url]}]
      (let [preset (mapv #(or (get % 5) (nth % 4)) sliders)
            params (reagent.core/atom defaults)
            clj-state (reagent.core/atom initial-clj)
            gate-seq (atom [])
            debounce (atom nil)
            request (atom nil)
            comparing? (reagent.core/atom false)
            playing? (reagent.core/atom (boolean animated?))
            metrics (reagent.core/atom [])
            error (reagent.core/atom nil)
            copy-label (reagent.core/atom "复制代码")
            canvas (atom nil)
            seek (atom nil)
            frame (atom nil)
            previous (atom nil)
            visible? (atom true)
            observer (atom nil)
            sim-t (atom start-t)
            initial {:mx -1 :my -1 :rotYaw 0 :rotPitch 0 :lastClickX -1 :lastClickY -1
                     :action nil :actionId 0}
            inter (atom initial)
            drag (atom nil)
            current-kernel (fn [] (some-> (.-KERNELS js/window) (aget kernel)))
            bind-canvas (fn [node] (reset! canvas node) nil)
            bind-seek (fn [node] (reset! seek node) nil)]
        (let [draw!
              (fn []
                (when-let [cv @canvas]
                  (if-let [kern (current-kernel)]
                    (try
                      (let [dpr (or (.-devicePixelRatio js/window) 1)
                            w (js/Math.round (* 960 dpr))
                            h (js/Math.round (* 520 dpr))
                            ctx (.getContext cv "2d")]
                        (when (not= w (.-width cv)) (set! (.-width cv) w))
                        (when (not= h (.-height cv)) (set! (.-height cv) h))
                        (.setTransform ctx (/ w 960) 0 0 (/ h 520) 0 0)
                        (.save ctx)
                        (try
                          (let [values (.draw kern ctx 960 520 (clj->js @params) @sim-t (clj->js @inter))]
                            (when-not (:kpis @clj-state)
                              (let [cards (js->clj values :keywordize-keys true)]
                                (when-not (= cards @metrics) (reset! metrics cards))))
                            (when @seek (set! (.-value @seek) @sim-t))
                            (reset! error nil))
                          (finally
                            (.restore ctx)
                            (when (:action @inter) (swap! inter assoc :action nil)))))
                      (catch :default e
                        (reset! playing? false)
                        (reset! error (str "绘制失败 · " (.-message e)))))
                    (reset! error (str "等待加载实验内核 · " kernel)))))

              stop!
              (fn []
                (when @frame (js/cancelAnimationFrame @frame))
                (reset! frame nil)
                (reset! previous nil))

              ;; Coalesce pointer and resize events with the next playback frame.
              queue!
              (fn [callback]
                (when (and @canvas @visible? (nil? @frame))
                  (reset! frame (js/requestAnimationFrame callback))))

              tick!
              (fn tick! [ts]
                (reset! frame nil)
                (when (and animated? @playing? @previous)
                  (swap! sim-t #(mod (+ % (* 0.00014 (min 50 (- ts @previous)))) 1)))
                (reset! previous ts)
                (draw!)
                (when (and animated? @playing? (current-kernel)) (queue! tick!)))
              schedule! (fn [] (queue! tick!))

              ;; Invalidate an old result as soon as input changes, even during debounce.
              cancel-compute!
              (fn []
                (js/clearTimeout @debounce)
                (when-let [controller @request]
                  (reset! request nil)
                  (.abort controller)))

              compute!
              (fn []
                (let [controller (js/AbortController.)
                      timeout (js/setTimeout #(.abort controller) 10000)
                      payload {:kernel kernel :params @params :t @sim-t :gate_seq @gate-seq}]
                  (reset! request controller)
                  (-> (js/fetch compute-url
                                (clj->js {:method "POST" :signal (.-signal controller)
                                          :headers {"Content-Type" "application/json"}
                                          :body (js/JSON.stringify (clj->js payload))}))
                      (.then (fn [response]
                               (when-not (.-ok response) (throw (js/Error. "HTTP")))
                               (.json response)))
                      (.then (fn [body]
                               (let [result (js->clj body :keywordize-keys true)]
                                 (when-not (and (true? (:ok result)) (= 4 (count (:kpis result))))
                                   (throw (js/Error. "KPI")))
                                 (when (identical? controller @request)
                                   (reset! clj-state (assoc result :source :live :t (:t payload)))))))
                      (.catch (fn [_]
                                (when (identical? controller @request)
                                  (swap! clj-state #(assoc (or initial-clj %) :source :offline))
                                  (schedule!))))
                      (.finally (fn []
                                  (js/clearTimeout timeout)
                                  (when (identical? controller @request) (reset! request nil)))))))

              recompute!
              (fn []
                (cancel-compute!)
                (swap! clj-state assoc :source :pending)
                (reset! debounce (js/setTimeout compute! 60)))

              ready!
              (fn []
                (draw!)
                (when @playing? (schedule!)))

              mount!
              (fn [_]
                (.addEventListener js/window "fem-ai-kernels-ready" ready!)
                (.addEventListener js/window "resize" schedule!)
                (when (.-IntersectionObserver js/window)
                  (reset! observer
                          (js/IntersectionObserver.
                           (fn [entries]
                             (reset! visible? (.-isIntersecting (aget entries 0)))
                             (if @visible? (schedule!) (stop!)))))
                  (.observe @observer @canvas))
                (ready!))

              unmount!
              (fn [_]
                (stop!)
                (cancel-compute!)
                (when @observer (.disconnect @observer))
                (.removeEventListener js/window "fem-ai-kernels-ready" ready!)
                (.removeEventListener js/window "resize" schedule!))

              clear-state!
              (fn []
                (when-let [state (some-> (current-kernel) .-_state)]
                  (when (.-delete state) (.delete state @canvas))))

              reset-lab!
              (fn []
                (clear-state!)
                (reset! inter initial)
                (reset! drag nil)
                (reset! sim-t start-t)
                (reset! params defaults)
                (reset! gate-seq [])
                (reset! comparing? false)
                (draw!)
                (recompute!))

              gate!
              (fn [gate]
                (if (= "reset" gate)
                  (do (reset! gate-seq [])
                      ;; The canvas resets to |0⟩, independent of the previous preparation.
                      (swap! params assoc 0 0 1 0))
                  (swap! gate-seq conj gate))
                (swap! inter #(-> % (assoc :action gate) (update :actionId inc)))
                (draw!)
                (recompute!))

              locate!
              (fn [e]
                (let [r (.getBoundingClientRect @canvas)]
                  (swap! inter assoc
                         :mx (* 960 (/ (- (.-clientX e) (.-left r)) (.-width r)))
                         :my (* 520 (/ (- (.-clientY e) (.-top r)) (.-height r))))))

              down!
              (fn [e]
                (when (and (.-isPrimary e) (zero? (.-button e)))
                  (locate! e)
                  (.setPointerCapture @canvas (.-pointerId e))
                  (reset! drag (assoc @inter :pointer (.-pointerId e)))
                  (schedule!)))

              move!
              (fn [e]
                (when (.-isPrimary e)
                  (locate! e)
                  (when-let [{:keys [mx my rotYaw rotPitch]} @drag]
                    (swap! inter assoc
                           :rotYaw (+ rotYaw (* 0.009 (- (:mx @inter) mx)))
                           :rotPitch (max -1.5 (min 1.5 (+ rotPitch (* 0.009 (- (:my @inter) my)))))))
                  (schedule!)))

              up!
              (fn [e]
                (when (= (.-pointerId e) (:pointer @drag))
                  (let [{:keys [mx my]} (locate! e)]
                    (when (< (js/Math.hypot (- mx (:mx @drag)) (- my (:my @drag))) 4)
                      (swap! inter assoc :lastClickX mx :lastClickY my)))
                  (reset! drag nil)
                  (schedule!)))

              export!
              (fn []
                (draw!)
                (let [link (.createElement js/document "a")]
                  (set! (.-download link) (str "FEM-AI-" id ".png"))
                  (set! (.-href link) (.toDataURL @canvas "image/png"))
                  (.click link)))

              copy!
              (fn []
                (if-let [clipboard (.-clipboard js/navigator)]
                  (-> (.writeText clipboard code)
                      (.then #(reset! copy-label "✓ 已复制"))
                      (.catch #(reset! copy-label "请手动复制")))
                  (reset! copy-label "请手动复制")))

              caption
              (fn []
                [:p.muted
                 (if (= :live (:source @clj-state))
                   "交互画布实时可视化 · 下方数值指标由 JVM Clojure 引擎实时求解"
                   "交互画布实时可视化 · 调整参数后请求 JVM Clojure 实时求解")])

              ;; Playback stays local. The badge identifies the sampled frame.
              kpis
              (fn []
                (let [{:keys [source kpis fn-name elapsed-ms edn-preview t]} @clj-state
                      live? (= :live source)]
                  [:<>
                   [:div.provenance
                    [:div.row {:role "status"}
                     (if kpis
                       [:strong
                        (case source
                          :live (str "⚡ JVM Clojure 实时算得 · " fn-name " · " elapsed-ms " ms")
                          :pending (str "JVM Clojure 计算中 · 上次结果 · " fn-name)
                          (str "◆ JVM Clojure 静态快照 · " fn-name))]
                       [:span.muted (if (= source :pending)
                                      "JVM Clojure 计算中 · 暂示画布指标"
                                      "JVM Clojure 结果不可用 · 当前为画布指标")])
                     (when (and kpis (not= source :pending))
                       [:span.muted
                        (str (when (= source :offline) "实时求解不可用 · ")
                             (when-not live? (if t "上次计算 · " "默认参数 · "))
                             "t = " (.toFixed (or t start-t) 3))])]
                    (when kpis
                      [:details
                       [:summary (if live? "查看 JVM Clojure 实时计算返回 (EDN)"
                                     "查看 JVM Clojure 快照 (EDN)")]
                       [:pre edn-preview]])]
                   (into [:div.grid.metrics]
                         (for [{:keys [k v]} (or kpis @metrics)]
                           [:div.box [:small k] [:b v]]))]))

              controls
              (fn []
                [:div.row
                 (when animated?
                   [:button.primary {:on-click #(if (swap! playing? not) (schedule!) (stop!))}
                    (if @playing? "Ⅱ 暂停" "▶ 播放")])
                 [:button {:on-click reset-lab!} "重置"]
                 [:input {:type "range" :aria-label "时间进度" :ref bind-seek
                          :min 0 :max 1 :step 0.001 :default-value start-t
                          :style {:flex "1 1 140px"}
                          :on-change (fn [e]
                                       (reset! playing? false)
                                       (stop!)
                                       (reset! sim-t (.. e -target -valueAsNumber))
                                       (draw!)
                                       (recompute!))}]
                 [:button {:class (when @comparing? "primary") :aria-pressed @comparing?
                           :on-click #(do (clear-state!)
                                          (reset! params (if (swap! comparing? not) preset defaults))
                                          (reset! gate-seq [])
                                          (schedule!)
                                          (recompute!))}
                  (if @comparing? "⇄ 恢复基准组" "⇄ 切换对照组")]
                 [:button {:on-click export!} "导出 PNG"]])

              slider-grid
              (fn []
                (into [:div.grid]
                      (map-indexed
                       (fn [i [label lo hi step]]
                         [:label.box
                          [:div.row.spread [:span label] [:b {:style {:color "#086963"}} (get @params i)]]
                          [:input {:type "range" :min lo :max hi :step step :value (get @params i)
                                   :aria-label label
                                   :on-change (fn [e]
                                                ;; Only the first two angles re-prepare the qubit.
                                                (when (and quantum-gates? (< i 2))
                                                  (reset! gate-seq []))
                                                (swap! params assoc i (.. e -target -valueAsNumber))
                                                (schedule!)
                                                (recompute!))}]])
                       sliders)))

              panel
              (fn []
                [:section.fem.panel.stack.not-prose {:id (str "lab-" id)}
                 [:div.row [:span.chip (str "实验 " id)] [:span.eyebrow day]]
                 [:h2 title] [:p lead]
                 (when formula
                   [:div.formula [nextjournal.clerk.render/render-katex formula {:inline? false}]])
                 [:canvas {:ref bind-canvas :aria-label title :width 960 :height 520
                           :style {:display "block" :width "100%" :height "auto" :aspect-ratio "960 / 520"
                                   :background "#101f32" :border-radius "12px" :touch-action "none"
                                   :cursor "crosshair"}
                           :on-pointer-down down! :on-pointer-move move! :on-pointer-up up!
                           :on-lost-pointer-capture #(reset! drag nil)
                           :on-pointer-cancel #(reset! drag nil)
                           :on-pointer-leave #(when-not @drag
                                                (swap! inter assoc :mx -1 :my -1)
                                                (schedule!))}]
                 [caption]
                 (when @error [:p.muted {:role "status"} @error])
                 [controls]
                 (when quantum-gates?
                   (into [:div.row [:span.eyebrow "拖动旋转 · 量子门"]]
                         (for [gate ["H" "X" "Y" "Z" "reset"]]
                           [:button {:on-click #(gate! gate)}
                            (if (= gate "reset") "重置 |0⟩" gate)])))
                 [kpis]
                 [slider-grid]
                 (when guide
                   [:details.box [:summary "观察与思考"] [:p guide]])
                 (into [:div.row] (map (fn [topic] [:span.chip topic]) syllabus))
                 (when code
                   [:details.box
                    [:summary "Clojure 算法实现代码"]
                    [:div.source.stack
                     [:div.row.spread
                      [:span (or code-lang "Clojure · 可直接求值")]
                      [:button {:on-click copy!} @copy-label]]
                     [:pre [:code code]]]])])]
          [(reagent.core/create-class
            {:component-did-mount mount!
             :component-did-update (fn [& _] (schedule!))
             :component-will-unmount unmount!
             :reagent-render panel})])))
   (let [defaults (mapv #(nth % 4) (:sliders opts))
         start-t (if (:animated? opts) 0.18 0.5)
         initial-clj (try
                       (when-let [compute-lab (requiring-resolve 'fem-ai.algo.dispatch/compute-lab)]
                         (compute-lab {:kernel (:kernel opts) :params defaults :t start-t :gate-seq []}))
                       (catch Exception _ nil))]
     (assoc opts :defaults defaults :start-t start-t :initial-clj initial-clj
            :compute-url "http://127.0.0.1:18440/eval-lab"))))

(defn- specimen-kpis [data]
  (->> [[:peak_force_kn "全程峰值载荷" " kN"]
        [:peak_j_kj_m2 "峰值 J 积分" " kJ/m²"]
        [:peak_ki_mpa_sqrt_m "峰值 KⅠ" " MPa·√m"]
        [:yield_strength_rp02_mpa "屈服强度 Rp0.2" " MPa"]
        [:max_strain_pct "最大工程应变" "%"]
        [:youngs_modulus_gpa "表观模量" " GPa"]]
       (keep (fn [[k label unit]]
               (when (pos? (get data k 0)) [label (str (get data k) unit)])))
       (take 4)
       vec))

(defn fea-verification-card [{:keys [fea-key title note mcp-case mcp-field]}]
  (let [{:keys [data material standard subtitle] :as specimen} (gmp/specimen-meta fea-key)
        args (gmp/viewport-args (or mcp-case (:mcp-case specimen))
                                (or mcp-field (:mcp-field specimen)))]
    (when-not (seq (:curve data))
      (throw (ex-info "试样缺少工程曲线" {:fea-key fea-key})))
    (wide
     '(fn [{:keys [title subtitle note material standard img curve badges url init tool]}]
        (let [dialog (atom nil)
              mode (reagent.core/atom :force)
              hover (reagent.core/atom nil)
              feedback (reagent.core/atom nil)
              sending? (reagent.core/atom false)]
          (let [request!
                (fn [rpc session]
                  (let [headers (cond-> {"Accept" "application/json, text/event-stream"}
                                  rpc (assoc "Content-Type" "application/json")
                                  session (assoc "Mcp-Session-Id" session))
                        opts (cond-> {:cache "no-store" :headers headers :signal (js/AbortSignal.timeout 3000)}
                               rpc (assoc :method "POST" :body (js/JSON.stringify (clj->js rpc))))]
                    (-> (js/fetch (str url (if rpc "/mcp" "/healthz")) (clj->js opts))
                        (.then (fn [response]
                                 (when-not (.-ok response)
                                   (throw (js/Error. (str "HTTP " (.-status response)))))
                                 (-> (.json response)
                                     (.then (fn [body]
                                              (when (.-error body) (throw (js/Error. "MCP")))
                                              [body (.get (.-headers response) "Mcp-Session-Id")]))))))))

                session!
                (fn [[_ session]]
                  ;; The bridge also publishes its session in /healthz when CORS hides custom headers.
                  (or session (-> (request! nil nil)
                                  (.then (fn [[info]] (.-session_id info))))))

                sync!
                (fn []
                  (reset! sending? true)
                  (reset! feedback "正在连接本机 GMP-ISE…")
                  (-> (request! init nil)
                      (.then session!)
                      (.then (fn [session]
                               (when-not (seq session) (throw (js/Error. "会话不可用")))
                               (request! tool session)))
                      (.then (fn [[body]]
                               (let [result (.-result body)
                                     message (some-> result .-content (aget 0) .-text)
                                     payload (or (some-> result .-structuredContent)
                                                 (when message
                                                   (try (js/JSON.parse message) (catch :default _ nil))))]
                                 (when (or (nil? result) (.-isError result) (false? (.-ok result))
                                           (false? (some-> payload .-ok)))
                                   (throw (js/Error. "视图同步失败")))
                                 (reset! feedback "已向桌面端当前模型同步视角与场变量。"))))
                      (.catch (fn [_]
                                (reset! feedback "同步失败，请检查本机 GMP-ISE、桌面桥接与浏览器访问权限。离线图表仍可使用。")))
                      (.finally (fn [] (reset! sending? false)))))

                plot
                (fn []
                  (let [force? (= :force @mode)
                        [x y xu yu xl yl] (if force?
                                           [:disp_mm :force_kn "mm" "kN" "位移" "载荷"]
                                           [:eng_strain_pct :eng_stress_mpa "%" "MPa" "工程应变" "工程应力"])
                        peak (apply max-key y curve)
                        xmax (apply max (map x curve))
                        ymax (* 1.1 (y peak))
                        px (fn [p] (+ 60 (* 392 (/ (x p) xmax))))
                        py (fn [p] (- 224 (* 184 (/ (y p) ymax))))
                        point (or @hover peak)
                        locate (fn [e]
                                 (let [r (.getBoundingClientRect (.-currentTarget e))
                                       mx (* 480 (/ (- (.-clientX e) (.-left r)) (.-width r)))
                                       my (* 280 (/ (- (.-clientY e) (.-top r)) (.-height r)))]
                                   (reset! hover (apply min-key
                                                        #(js/Math.hypot (- (px %) mx) (- (py %) my))
                                                        curve))))]
                    [:div.box
                     [:div.row.spread
                      (for [[k label] [[:force "载荷–位移"] [:stress "应力–应变"]]]
                        [:button {:key (name k) :aria-pressed (= k @mode)
                                  :class (when (= k @mode) "primary")
                                  :on-click #(do (reset! hover nil) (reset! mode k))} label])]
                     [:svg {:viewBox "0 0 480 280" :role "img" :aria-label (str yl "与" xl "采样曲线")
                            :style {:display "block" :width "100%" :cursor "crosshair"}
                            :font-size 13 :fill "#526473"
                            :on-pointer-down locate :on-pointer-move locate :on-pointer-leave #(reset! hover nil)}
                      [:text {:x 10 :y 22} (str yl " / " yu)]
                      [:text {:x 466 :y 273 :text-anchor "end"} (str xl " / " xu)]
                      (for [i (range 5)]
                        (let [tx (+ 60 (* 98 i)) ty (- 224 (* 46 i))]
                          [:g {:key i}
                           [:path {:stroke "#dde5e3" :d (str "M60 " ty "H452 M" tx " 40V224")}]
                           [:text {:x 53 :y (+ 4 ty) :text-anchor "end"} (.toFixed (* ymax (/ i 4)) 1)]
                           [:text {:x tx :y 244 :text-anchor "middle"}
                            (.toFixed (* xmax (/ i 4)) (if (< xmax 0.01) 4 3))]]))
                      [:polyline {:points (apply str (map #(str (px %) "," (py %) " ") curve))
                                  :stroke "#086963" :stroke-width 2.6 :fill "none" :stroke-linejoin "round"}]
                      (map-indexed (fn [i p]
                                     [:circle {:key i :cx (px p) :cy (py p) :r 2.4 :fill "#086963"}]) curve)
                      [:circle {:cx (px peak) :cy (py peak) :r 6 :stroke "white" :stroke-width 2 :fill "#d88723"}]
                      (when @hover
                        [:g
                         [:path {:d (str "M60 " (py point) "H452 M" (px point) " 40V224")
                                 :stroke "#496277" :stroke-dasharray "4 4"}]
                         [:circle {:cx (px point) :cy (py point) :r 5 :fill "#101f32" :stroke "white"}]])]
                     [:div.row.spread
                      [:b {:style {:color (if @hover "#086963" "#9e5812")}}
                       (if @hover "采样读数" "● 采样峰值")]
                      [:span (str (.toFixed (x point) 5) " " xu "  /  " (.toFixed (y point) 3) " " yu)]]]))]
            (fn []
              [:section.fem.panel.stack.not-prose
               [:div.row.spread [:span.eyebrow "GMP-ISE  /  有限元实算验证"]
                [:span.chip (str material " · " standard)]]
               [:h2 title]
               [:div.grid
                [:div {:style {:min-width 0}}
                 [:button.vtk {:on-click #(.showModal @dialog) :title "点击放大 VTK 云图"}
                  [:img {:src img :alt (str title " · VTK 云图")}]]]
                [plot]]
               [:div.row.spread.muted
                [:span (str subtitle " · 点击云图放大")]
                [:span (str (count curve) " 个采样点 · 采样峰值可能低于全程峰值")]]
               [:dialog {:ref (fn [node] (reset! dialog node) nil)
                         :aria-label (str title " · 放大云图") :on-click #(.close @dialog)}
                [:div.row.spread {:style {:color "white" :padding "8px 0"}}
                 [:b title] [:button "关闭 ×"]]
                [:img {:src img :alt title :style {:width "min(94vw, 1400px)"}}]]
               (into [:div.grid.metrics] (for [[label value] badges] [:div.box [:small label] [:b value]]))
               (when note [:p note])
               [:div.row
                [:button.primary {:on-click sync! :disabled @sending?} "⚡ 同步 GMP-ISE 桌面端三维视图"]
                [:span.muted {:role "status"} @feedback]]]))))
     {:title (or title (:title specimen)) :note note :subtitle subtitle :material material
      :standard standard :img (:img data) :curve (:curve data) :badges (specimen-kpis data)
      :url (gmp/mcp-url) :init gmp/initialize-rpc :tool (gmp/tool-rpc "control_gui_viewport" args)})))
