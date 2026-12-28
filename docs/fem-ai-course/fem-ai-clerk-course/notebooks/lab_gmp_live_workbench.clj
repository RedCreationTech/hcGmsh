^{:nextjournal.clerk/visibility {:code :hide}}
(ns lab-gmp-live-workbench
  (:require [nextjournal.clerk :as clerk]
            [fem-ai.gmp-mcp :as gmp]
            [fem-ai.viewers :as v]))

(v/course-nav :workbench)

(v/hero-banner
 {:badge "GMP-ISE · LIVE MCP"
  :title "有限元仿真工作台"
  :subtitle "在 Clerk 中检查 GMP-ISE 桌面连接、核验试样载荷响应，并用 MCP 数据选择下一轮仿真与试验。"
  :stats [{:label "真实试样" :value "6"}
          {:label "MCP 分析数据包" :value "9"}
          {:label "本地 MCP 端口" :value "18430"}]})

;; ## 1. GMP-ISE 实时连接与诊断
;;
;; **Clojure Clerk → gmp_mcp（:18430）→ GMP-ISE Qt6/VTK 桌面（:18420）→ 参数化有限元求解器**
;;
;; Clerk 的 JVM 通过 HTTP 调用本地 MCP 服务。健康检查读取 `/healthz`。仿真和视图操作通过 `/mcp` 发送 JSON-RPC 2.0 请求，客户端用 `initialize` 建立会话，并在 `tools/call` 请求中携带服务端返回的 `Mcp-Session-Id`。桌面桥接负责将算例和场变量同步到 Qt6/VTK 视口。
;;
;; 重新求值下列单元即可更新诊断。用 `:online?` 确认 MCP 进程是否可达，用 `:gui-bridge-online?` 判断桌面联动是否可用。以下曲线读取随课程发布的 GMP-ISE 求解与分析快照，离线时仍可查看。

^{::clerk/no-cache true
  ::clerk/visibility {:code :show :result :show}}
(gmp/health)

;; ## 2. 六个 3D / 2D 试样的有限元核验
;;
;; 展开真实 VTK 云图查看局部场，结合载荷曲线定位峰值或载荷突变。连接桌面后，可用各卡片的同步按钮将对应算例和场变量调入 GMP-ISE。

^{::clerk/visibility {:code :hide :result :hide}}
(defn verification-card [specimen-key note]
  (let [{:keys [title mcp-case mcp-field]} (gmp/specimen-meta specimen-key)]
    (v/fea-verification-card {:fea-key specimen-key
                              :title title
                              :note note
                              :mcp-case mcp-case
                              :mcp-field mcp-field})))

(verification-card :tensile_q235_3d "Q235 单轴拉伸。对照标距段场分布，沿曲线辨认弹性段、屈服与硬化。")

(verification-card :biaxial_3d "十字形双轴拉伸。检查交叉区的载荷传递及两轴共同加载下的场分布。")

(verification-card :thermal_3d "高温热力耦合。结合温度边界与载荷历程，识别热机械响应中的载荷峰值。")

(verification-card :mt20_notch "MT2.0 缺口试样。观察缺口附近的场梯度，并与第 3.2 节的反演可辨识性比较关联。")

(verification-card :senb_fracture "SENB 单边缺口弯曲。结合裂尖场与 J 积分、I 型应力强度因子读数。")

(verification-card :compression_2d "二维压缩。对照压缩载荷与位移，观察压缩加载下的应力分布。")

;; ### 六试样力–位移叠图
;;
;; 曲线保留原始采样顺序和单位。不同几何、温度与载荷路径都会影响整体响应，跨试样读数用于比较载荷量级和曲线形态。

^{::clerk/visibility {:code :show :result :show}}
(let [rows (into []
                 (mapcat (fn [{:keys [title data]}]
                           (map-indexed (fn [step point]
                                          (assoc (select-keys point [:disp_mm :force_kn])
                                                 :specimen title :step step))
                                        (:curve data))))
                 (gmp/all-specimens))]
  (v/vl-chart
   {:title "六试样力–位移响应"
    :height 320
    :data {:values rows}
    :mark {:type "line" :strokeWidth 2.2 :point {:filled true :size 22}}
    :encoding {:x {:field "disp_mm" :type "quantitative" :title "位移 (mm)"}
               :y {:field "force_kn" :type "quantitative" :title "力 (kN)"}
               :color {:field "specimen" :type "nominal" :title "试样"
                       :legend {:orient "bottom" :columns 2 :labelLimit 280}}
               :order {:field "step" :type "quantitative"}
               :tooltip [{:field "specimen" :type "nominal" :title "试样"}
                         {:field "disp_mm" :type "quantitative" :title "位移 (mm)" :format ".4f"}
                         {:field "force_kn" :type "quantitative" :title "力 (kN)" :format ".2f"}]}}))

;; ## 3. MCP 参数化分析与 AI 试验设计
;;
;; 每个仪表盘都从 `gmp/load-bundle` 读取 GMP-ISE 数据，再用可见的 Clojure 单元完成单位转换、指标计算与绘图。

;; ### 3.1 厚度 DOE 与试验机过载阈值
;;
;; Q235 拉伸试样采用解析扫参。厚度从 m 转为 mm，并用「峰值载荷 ÷ 量程利用率」从数据反推试验机量程。悬停可同时查看载荷与安全状态。

^{::clerk/visibility {:code :show :result :show}}
(let [{:keys [points overload_count]} (:doe_thickness (gmp/load-bundle))
      {:keys [estimated_peak_load_kn load_utilization_pct]}
      (first (filter (comp pos? :load_utilization_pct) points))
      capacity-kn (/ (* 100.0 estimated_peak_load_kn) load_utilization_pct)
      rows (mapv #(assoc % :thickness_mm (* 1000.0 (:param_value %))) points)]
  (v/vl-chart
   {:title {:text "试样厚度与预计峰值载荷"
            :subtitle (format "试验机量程 %.0f kN · 过载点 %d / %d"
                              capacity-kn overload_count (count rows))}
    :height 225
    :layer [{:data {:values rows}
             :mark {:type "line" :color "#087c78" :point {:filled true :size 52}}
             :encoding {:x {:field "thickness_mm" :type "quantitative" :title "厚度 (mm)"
                            :scale {:zero false}}
                        :y {:field "estimated_peak_load_kn" :type "quantitative"
                            :title "预计峰值载荷 (kN)"}
                        :tooltip [{:field "thickness_mm" :type "quantitative" :title "厚度 (mm)"}
                                  {:field "estimated_peak_load_kn" :type "quantitative"
                                   :title "峰值载荷 (kN)" :format ".2f"}
                                  {:field "load_utilization_pct" :type "quantitative"
                                   :title "量程利用率 (%)" :format ".2f"}
                                  {:field "safety_status" :type "nominal" :title "安全状态"}]}}
            {:data {:values [{:capacity_kn capacity-kn}]}
             :mark {:type "rule" :color "#b84d34" :strokeDash [7 4] :strokeWidth 2}
             :encoding {:y {:field "capacity_kn" :type "quantitative"}
                        :tooltip [{:field "capacity_kn" :type "quantitative"
                                   :title "过载阈值 (kN)"}]}}]}))

;; ### 3.2 Fisher 信息与 D 最优性
;;
;; 同为 SS304，MT2.0 缺口产生更丰富的多轴应变梯度，给最难分辨的参数组合提供了更多信息。对照两图的对数刻度，观察常规哑铃试样几乎为零的最小特征值与更大的条件数。在本组参数和观测配置下，MT2.0 的逆问题更稳定，D 最优性评分也更高。

^{::clerk/width :wide
  ::clerk/visibility {:code :show :result :show}}
(let [{:keys [identifiability_mt20 identifiability_dogbone]} (gmp/load-bundle)
      cases [["MT2.0 缺口" identifiability_mt20] ["常规哑铃" identifiability_dogbone]]
      spectrum (vec (for [[specimen {:keys [eigenvalues]}] cases
                          [i value] (map-indexed vector eigenvalues)]
                      {:specimen specimen :mode (inc i) :eigenvalue value}))
      diagnostics (mapv (fn [[specimen result]]
                          (assoc (select-keys result [:condition_number :d_optimality_score])
                                 :specimen specimen))
                        cases)
      colors {:field "specimen" :type "nominal" :title "试样"
              :scale {:domain (mapv first cases) :range ["#087c78" "#b45e3e"]}
              :legend {:orient "bottom"}}]
  (v/vl-chart
   {:autosize {:type "pad" :contains "content"}
    :spacing 28
    :hconcat [{:title "Fisher 信息矩阵特征值"
               :width 300 :height 215
               :data {:values spectrum}
               :mark {:type "line" :point {:filled true :size 65}}
               :encoding {:x {:field "mode" :type "ordinal" :title "特征值序号"}
                          :y {:field "eigenvalue" :type "quantitative" :title "特征值"
                              :scale {:type "log"} :axis {:format ".0e"}}
                          :color colors
                          :tooltip [{:field "specimen" :type "nominal" :title "试样"}
                                    {:field "mode" :type "ordinal" :title "序号"}
                                    {:field "eigenvalue" :type "quantitative" :title "特征值" :format ".3e"}]}}
              {:title "矩阵条件数"
               :width 255 :height 215
               :data {:values diagnostics}
               :mark {:type "point" :filled true :size 110}
               :encoding {:x {:field "specimen" :type "nominal" :title nil
                              :sort (mapv first cases) :axis {:labelAngle 0}}
                          :y {:field "condition_number" :type "quantitative" :title "条件数"
                              :scale {:type "log"} :axis {:format ".0e"}}
                          :color colors
                          :tooltip [{:field "specimen" :type "nominal" :title "试样"}
                                    {:field "condition_number" :type "quantitative" :title "条件数" :format ".3e"}
                                    {:field "d_optimality_score" :type "quantitative"
                                     :title "D 最优性评分" :format ".2f"}]}}]}))

;; ### 3.3 贝叶斯主动学习与 A-Basis 许用值
;;
;; 区间线段表示屈服强度的均值 ±1 个标准差，圆点表示均值，菱形表示 A-Basis 许用值。许用值采用单侧 99% 覆盖率与 95% 置信度的口径。补测建议来自 MCP 返回的候选工况。

^{::clerk/visibility {:code :show :result :show}}
(let [{:keys [observed_count prior_mean_mpa prior_std_mpa prior_a_basis_mpa
              posterior_mean_mpa posterior_std_mpa posterior_a_basis_mpa
              recommended_next_test]} (:bayesian_al (gmp/load-bundle))
      rows (mapv (fn [[stage mean sigma allowable]]
                   {:stage stage :mean_mpa mean :std_mpa sigma :a_basis_mpa allowable
                    :lower_mpa (- mean sigma) :upper_mpa (+ mean sigma)})
                 [["先验" prior_mean_mpa prior_std_mpa prior_a_basis_mpa]
                  ["后验" posterior_mean_mpa posterior_std_mpa posterior_a_basis_mpa]])
      reduction-pct (* 100.0 (- 1.0 (/ posterior_std_mpa prior_std_mpa)))
      x-axis {:type "quantitative" :title "强度 (MPa)" :scale {:zero false}}]
  (v/vl-chart
   {:title {:text "Ti-6Al-4V 屈服强度与 A-Basis 更新"
            :subtitle [(format "%d 个观测 · 标准差缩小 %.1f%% · A-Basis 增加 %.1f MPa"
                               observed_count reduction-pct
                               (- posterior_a_basis_mpa prior_a_basis_mpa))
                       (str "推荐补测：" recommended_next_test)]}
    :height 135
    :data {:values rows}
    :encoding {:y {:field "stage" :type "nominal" :sort ["先验" "后验"] :title nil}
               :tooltip [{:field "stage" :type "nominal" :title "阶段"}
                         {:field "mean_mpa" :type "quantitative" :title "均值 (MPa)"}
                         {:field "std_mpa" :type "quantitative" :title "标准差 (MPa)"}
                         {:field "a_basis_mpa" :type "quantitative" :title "A-Basis (MPa)"}]}
    :layer [{:mark {:type "rule" :color "#087c78" :strokeWidth 5}
             :encoding {:x (assoc x-axis :field "lower_mpa")
                        :x2 {:field "upper_mpa"}}}
            {:mark {:type "point" :filled true :color "#123d45" :size 92}
             :encoding {:x (assoc x-axis :field "mean_mpa")}}
            {:mark {:type "point" :shape "diamond" :filled true :color "#b45e3e" :size 115}
             :encoding {:x (assoc x-axis :field "a_basis_mpa")}}]}))

;; ### 3.4 混合试验实时补偿（HSRC）
;;
;; 逐轮比较物理子结构接口的位移与力跟踪误差。悬停可同时查看峰值时滞，判断补偿后跟踪幅值与时序的改善。

^{::clerk/visibility {:code :show :result :show}}
(let [{:keys [convergence_history converged]} (:hsrc (gmp/load-bundle))
      rows (vec (for [{:keys [iteration disp_rms_err_pct force_rms_err_pct peak_lag_ms]}
                      convergence_history
                      [signal error] [["位移" disp_rms_err_pct] ["力" force_rms_err_pct]]]
                  {:iteration iteration :signal signal :rms_pct error :peak_lag_ms peak_lag_ms}))]
  (v/vl-chart
   {:title {:text "接口 RMS 跟踪误差"
            :subtitle (if converged "MCP 判定：达到收敛条件" "MCP 判定：尚未达到收敛条件")}
    :height 225
    :data {:values rows}
    :mark {:type "line" :point {:filled true :size 60}}
    :encoding {:x {:field "iteration" :type "ordinal" :title "补偿迭代"}
               :y {:field "rms_pct" :type "quantitative" :title "RMS 跟踪误差 (%)"}
               :color {:field "signal" :type "nominal" :title "跟踪量"}
               :tooltip [{:field "iteration" :type "ordinal" :title "迭代"}
                         {:field "signal" :type "nominal" :title "跟踪量"}
                         {:field "rms_pct" :type "quantitative" :title "RMS 误差 (%)"}
                         {:field "peak_lag_ms" :type "quantitative" :title "峰值时滞 (ms)"}]}}))

;; ### 3.5 高级材料本构
;;
;; #### Hill’48 各向异性屈服与 von Mises 对照
;;
;; 在平面应力主轴坐标中按采样角度闭合曲线。两轴刻度相同，便于比较偏离程度。沿 σₓ = σᵧ 方向可观察等双轴拉伸下的屈服差异。

^{::clerk/visibility {:code :show :result :show}}
(let [{:keys [hill48_locus vonmises_locus equibiaxial_ratio]} (:yield_locus (gmp/load-bundle))
      rows (into (mapv #(assoc % :model "Hill’48") hill48_locus)
                 (map #(assoc % :model "von Mises") vonmises_locus))
      limit (* 10 (Math/ceil (/ (apply max (mapcat (fn [{:keys [sigma_x_mpa sigma_y_mpa]}]
                                                    [(abs sigma_x_mpa) (abs sigma_y_mpa)])
                                                  rows))
                                 10.0)))
      stress-scale {:domain [(- limit) limit] :nice false}]
  (v/vl-chart
   {:title {:text "SS304 平面应力屈服轨迹"
            :subtitle (format "等双轴屈服应力 / 轧向单轴屈服应力 = %.3f" equibiaxial_ratio)}
    :width 350 :height 350
    :autosize {:type "pad" :contains "content"}
    :data {:values rows}
    :mark {:type "line" :strokeWidth 2.2}
    :encoding {:x {:field "sigma_x_mpa" :type "quantitative" :title "σₓ (MPa)" :scale stress-scale}
               :y {:field "sigma_y_mpa" :type "quantitative" :title "σᵧ (MPa)" :scale stress-scale}
               :order {:field "angle_deg" :type "quantitative"}
               :color {:field "model" :type "nominal" :title "屈服准则" :legend {:orient "bottom"}}
               :strokeDash {:field "model" :type "nominal" :legend nil}
               :tooltip [{:field "model" :type "nominal" :title "屈服准则"}
                         {:field "angle_deg" :type "quantitative" :title "角度 (°)"}
                         {:field "sigma_x_mpa" :type "quantitative" :title "σₓ (MPa)"}
                         {:field "sigma_y_mpa" :type "quantitative" :title "σᵧ (MPa)"}]}}))

;; #### Larson–Miller 蠕变持久
;;
;; 曲线显示固定温度与应力下的蠕变应变历程。竖线分别标记第三阶段起点和 Larson–Miller 预测断裂时间。断裂时间取自分析结果，曲线末点取自时程采样。

^{::clerk/visibility {:code :show :result :show}}
(let [{:keys [creep_curve temperature_c applied_stress_mpa larson_miller_p
              tertiary_onset_hr rupture_time_hr]} (:creep (gmp/load-bundle))
      milestones [{:event "第三阶段起点" :time_hr tertiary_onset_hr}
                  {:event "预计断裂" :time_hr rupture_time_hr}]]
  (v/vl-chart
   {:title {:text "Inconel 718 蠕变应变–时间"
            :subtitle (format "%.0f °C · %.0f MPa · Larson–Miller P = %.2f"
                              (double temperature_c) (double applied_stress_mpa) larson_miller_p)}
    :height 235
    :encoding {:x {:field "time_hr" :type "quantitative" :title "时间 (h)"}}
    :layer [{:data {:values creep_curve}
             :mark {:type "line" :color "#087c78" :strokeWidth 2.3}
             :encoding {:y {:field "creep_strain_pct" :type "quantitative" :title "蠕变应变 (%)"}
                        :tooltip [{:field "time_hr" :type "quantitative" :title "时间 (h)" :format ".2f"}
                                  {:field "creep_strain_pct" :type "quantitative"
                                   :title "蠕变应变 (%)" :format ".3f"}
                                  {:field "damage" :type "quantitative" :title "损伤变量" :format ".3f"}]}}
            {:data {:values milestones}
             :mark {:type "rule" :strokeDash [6 4] :strokeWidth 2}
             :encoding {:color {:field "event" :type "nominal" :title "事件" :legend {:orient "bottom"}
                                :scale {:range ["#b84d34" "#6f638d"]}}
                        :tooltip [{:field "event" :type "nominal" :title "事件"}
                                  {:field "time_hr" :type "quantitative" :title "时间 (h)"}]}}]}))

;; #### 氢脆对照（Air / H₂）
;;
;; 同一应变轴上比较空气和高压氢气中的慢应变速率拉伸响应。氢气曲线保留断裂下降段及首个归零点，其后的补零用于对齐导出表格。

^{::clerk/visibility {:code :show :result :show}}
(let [{:keys [comparison_curve hydrogen_pressure_mpa hei_elongation_pct hei_strength_pct]}
      (:hydrogen (gmp/load-bundle))
      [origin & loaded] comparison_curve
      [h2-loaded h2-padding] (split-with (comp pos? :h2_stress_mpa) loaded)
      h2-curve (concat [origin] h2-loaded (take 1 h2-padding))
      rows (vec (for [[environment stress-key curve]
                      [["Air" :air_stress_mpa comparison_curve] ["H₂" :h2_stress_mpa h2-curve]]
                      point curve]
                  {:environment environment :strain_pct (:strain_pct point)
                   :stress_mpa (stress-key point)}))]
  (v/vl-chart
   {:title {:text "45 钢在空气与氢气中的应力–应变"
            :subtitle (format "氢压 %.0f MPa · 延伸率降幅 %.1f%% · 抗拉强度降幅 %.1f%%"
                              (double hydrogen_pressure_mpa) hei_elongation_pct hei_strength_pct)}
    :height 245
    :data {:values rows}
    :mark {:type "line" :strokeWidth 2.3}
    :encoding {:x {:field "strain_pct" :type "quantitative" :title "应变 (%)"}
               :y {:field "stress_mpa" :type "quantitative" :title "应力 (MPa)"}
               :color {:field "environment" :type "nominal" :title "环境"}
               :tooltip [{:field "environment" :type "nominal" :title "环境"}
                         {:field "strain_pct" :type "quantitative" :title "应变 (%)"}
                         {:field "stress_mpa" :type "quantitative" :title "应力 (MPa)"}]}}))

;; #### Chaboche 循环滞回与棘轮累积
;;
;; 左图按求解采样顺序连线，保留加载与卸载支路。右图用逐周次棘轮应变刻画滞回环沿应变轴的偏移。

^{::clerk/width :wide
  ::clerk/visibility {:code :show :result :show}}
(let [{:keys [ratcheting_curve cycle_summary mean_stress_mpa stress_amplitude_mpa
              steady_ratcheting_rate_pct_per_cycle]} (:chaboche (gmp/load-bundle))
      rows (into [] (map-indexed #(assoc %2 :step %1)) ratcheting_curve)]
  (v/vl-chart
   {:title {:text "SS304 非对称应力循环"
            :subtitle (format "平均应力 %.0f MPa · 应力幅 %.0f MPa · 稳态棘轮速率 %.4f%% / 周次"
                              (double mean_stress_mpa) (double stress_amplitude_mpa)
                              steady_ratcheting_rate_pct_per_cycle)}
    :autosize {:type "pad" :contains "content"}
    :spacing 28
    :hconcat [{:title "循环应力–应变滞回"
               :width 330 :height 265
               :data {:values rows}
               :mark {:type "line" :strokeWidth 1.8}
               :encoding {:x {:field "strain_pct" :type "quantitative" :title "应变 (%)"}
                          :y {:field "stress_mpa" :type "quantitative" :title "应力 (MPa)"}
                          :order {:field "step" :type "quantitative"}
                          :color {:field "cycle" :type "ordinal" :title "周次" :legend {:orient "bottom"}
                                  :scale {:scheme "viridis"}}
                          :tooltip [{:field "cycle" :type "ordinal" :title "周次"}
                                    {:field "strain_pct" :type "quantitative" :title "应变 (%)"}
                                    {:field "stress_mpa" :type "quantitative" :title "应力 (MPa)"}]}}
              {:title "逐周次棘轮应变"
               :width 260 :height 265
               :data {:values cycle_summary}
               :mark {:type "line" :color "#087c78" :point {:filled true :size 55}}
               :encoding {:x {:field "cycle" :type "ordinal" :title "周次"}
                          :y {:field "ratchet_strain_pct" :type "quantitative" :title "棘轮应变 (%)"}
                          :tooltip [{:field "cycle" :type "ordinal" :title "周次"}
                                    {:field "ratchet_strain_pct" :type "quantitative"
                                     :title "棘轮应变 (%)"}
                                    {:field "peak_strain_pct" :type "quantitative"
                                     :title "峰值应变 (%)"}]}}]}))

;; ## 4. 可复制的 Clojure MCP 自动化配方
;;
;; 在连接 GMP-ISE 的 Clojure REPL 中逐条执行注释块内的表单。调用使用当前服务 `tools/list` 公布的工具 ID。查看每次返回的 `:ok`、`:result` 或 `:error` 后再继续。提交求解时使用刚生成的 Snapshot v2 路径，贝叶斯更新时传入自己的批次观测。打开工作台时，这些配方保持在 `comment` 内。

^{::clerk/visibility {:code :show :result :hide}}
(comment
  ;; 若在独立 REPL 会话中执行，先加载 fem-ai.gmp-mcp 命名空间（别名为 gmp）。
  ;; generate_parametric_specimen · 生成 3D Q235 参数化试样和 Snapshot v2。
  (gmp/call-tool "create_specimen_simulation"
                 {:case_name "clerk_q235_thickness_004"
                  :template_id "tensile_dogbone"
                  :material_id "steel_q235"
                  :dim 3 :geometry {:thickness 0.004}
                  :target_displacement_mm 0.8
                  :export_snapshot true :sync_gui true})

  ;; run_specimen_simulation · 将指定快照提交到远程求解队列。
  (defn submit-specimen! [snapshot-dir]
    (gmp/call-tool "submit_remote_job"
                   {:snapshot_dir snapshot-dir :confirm_submit true}))
  ;; (submit-specimen! "/absolute/path/to/snapshot-v2")

  ;; run_parametric_doe · 以 m 为单位扫描厚度，按 100 kN 量程校核。
  (gmp/call-tool "run_specimen_doe_sweep"
                 {:template_id "tensile_dogbone" :material_id "steel_q235"
                  :mode "analytical" :sweep_param "thickness"
                  :values [0.002 0.003 0.004 0.005 0.006 0.007 0.008 0.01]
                  :machine_capacity_kn 100})

  ;; run_bayesian_active_learning · 每条观测提供 batch_id、yield_mpa、temp_c 与 strain_rate。
  (defn update-allowables! [observed-batches]
    (gmp/call-tool "update_bayesian_allowables_active_learning"
                   {:material_id "ti6al4v" :observed_batches observed-batches
                    :prior_yield_mean_mpa 880 :prior_yield_std_mpa 57.2}))
  ;; (update-allowables! observed-batches)

  ;; control_gui_viewport · 对当前打开的算例切换应力场与轴测视角。
  (gmp/call-tool "control_gui_viewport"
                 {:array "vonmises_stress" :view_preset 4 :time_step 0
                  :show_results_plot true :curve_mode "load_disp"}))
