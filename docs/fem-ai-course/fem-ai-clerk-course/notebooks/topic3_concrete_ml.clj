^{:nextjournal.clerk/visibility {:code :hide}}
(ns topic3-concrete-ml
  (:require [nextjournal.clerk :as clerk]
            [fem-ai.algo.topic3 :as algo3]
            [fem-ai.gmp-mcp :as gmp]
            [fem-ai.viewers :as v]))

(v/course-nav :topic3)
(v/load-kernel-runtime! [3])

(v/hero-banner
 {:badge "FEM–AI · 专题三"
  :title "机器学习混凝土性能预测"
  :subtitle "从配合比与龄期预测强度，从无损信号与波动方程推断内部状态。"
  :stats [{:label "课程" :value "4 天"}
          {:label "交互实验" :value "5 节"}
          {:label "工程复核" :value "GMP-ISE"}]})

(defn- specimen-link [fea-key]
  (select-keys (gmp/specimen-meta fea-key) [:mcp-case :mcp-field]))

;; 每节先看物理量、单位与假设，再用交互实验改变一个变量，最后用 Clojure 重算关键量。
;; 代码中的经验系数和合成基准用于练习。工程标定需要同批试样的配合比、养护和检测记录。
;; 下方可见代码中的 `algo3` 是 `fem-ai.algo.topic3` 的别名，图表直接使用这些函数的计算结果。
;;
;; ## Day 1 全天 · 配合比到强度
;;
;; ### 3.1 混凝土抗压强度预测：正则化线性模型、KNN 与 SVR
;;
;; 设 $w=m_w/m_c$ 为水灰比、$t$ 为养护龄期（天）、$f_{28}$ 为参考配合比的
;; 28 天抗压强度（MPa）。在胶凝材料、含气量与养护条件相近时，较高的水灰比通常对应
;; 较多的毛细孔隙；水化继续进行，强度随龄期上升。把 Abrams 指数关系与 Bolomey
;; 水泥水比线性关系分别归一到相同参考点 $w_0$，再乘上教学用龄期系数 $\beta(t)$。
;;
;; $$
;; \begin{aligned}
;; \beta(t)&=\exp\!\left[s\left(1-\sqrt{28/t}\right)\right],\\
;; f_{\mathrm{Abrams}}(w,t)&=\beta(t) f_{28} B^{\,w_0-w},\\
;; f_{\mathrm{Bolomey}}(w,t)&=\beta(t)f_{28}
;; \frac{1/w-b}{1/w_0-b}.
;; \end{aligned}
;; $$
;;
;; 两条经验关系在参考点相交，跨配比区间的斜率可用留出的试验检验。
;; 标准化所用的均值和标准差由各训练折计算。$\rho=0$ 给出 Ridge 的 L2 收缩，
;; $\rho=1$ 给出 Lasso 的 L1 稀疏化。KNN 对标准化空间中最近的 $k$ 个邻居取均值；
;; 增大 $k$ 扩大平滑范围。RBF-SVR 用 $\epsilon$ 不敏感损失
;; $\max(0,|y-\hat y|-\epsilon)$ 和核 $K(x,x')=\exp(-\gamma\|x-x'\|^2)$
;; 表达非线性。用相同留出折比较 $R^2$、MAE、MSE 和 RMSE，后者与目标同为 MPa。
;;
;; $$
;; \min_{\beta_0,\boldsymbol\beta}\ \sum_i
;; (y_i-\beta_0-\mathbf{x}_i^\top\boldsymbol\beta)^2+
;; \alpha\left[\frac{1-\rho}{2}\|\boldsymbol\beta\|_2^2+
;; \rho\|\boldsymbol\beta\|_1\right].
;; $$

(v/interactive-lab {:id "3.1"
                    :day "专题三 · Day 1 全天"
                    :title "混凝土抗压强度预测：正则化线性模型、KNN 与 SVR"
                    :kernel "concrete_reg_knn_svr"
                    :topic 3
                    :animated? false
                    :lead "混凝土强度随水灰比非线性变化。用同一数据划分比较 Ridge、Lasso、KNN 和 SVR，标准化只在训练折上拟合，避免测试数据泄漏。"
                    :formula "\\begin{aligned} \\text{Elastic Net:}\\;& \\min_{\\beta_0,\\boldsymbol{\\beta}}\\ \\lVert\\mathbf{y}-\\beta_0\\mathbf{1}-X\\boldsymbol{\\beta}\\rVert_2^2+\\alpha\\left[\\frac{1-\\rho}{2}\\lVert\\boldsymbol{\\beta}\\rVert_2^2+\\rho\\lVert\\boldsymbol{\\beta}\\rVert_1\\right] \\\\[4pt] \\text{Abrams:}\\;& f_c(w,t)=\\beta(t)\\,f_{28}\\,B^{w_0-w} \\end{aligned}"
                    :guide "提高 Lasso 惩罚后，哪些系数先归零？再增加 KNN 邻居数，水灰比较低处的曲率怎样变化？"
                    :syllabus ["混凝土抗压强度监督回归建模、UCI 数据库清洗、缺失值检查与 Z-Score 标准化"
             "线性回归、损失函数、过拟合与正则化家族：OLS / Ridge / Lasso / ElasticNet"
             "K 近邻（KNN）：欧氏距离、标准化必要性与最优 K 值偏差-方差权衡"
             "支持向量回归（SVR）：ε-不敏感带、支持向量、多项式/RBF 核函数与 R²/MAE/MSE/RMSE 评价"]
                    :sliders [["正则化强度 α (Ridge/Lasso)" 0.0 10.0 0.1 2.0 7.5]
            ["KNN 邻域样本数 K" 1 20 1 5 16]
            ["预测模型 (0=SVR 1=Ridge 2=Lasso 3=KNN)" 0 3 1 0 2]]
                    :code ";; Clojure · 3.1 Abrams–Bolomey、坐标下降与 RBF-SVR
(letfn [(square [x] (* x x))
        (mean [xs] (/ (reduce + xs) (double (count xs))))
        (dot [xs ys] (reduce + (map * xs ys)))
        (empirical-strength [wc age]
          (let [maturity (Math/exp (* 0.25 (- 1.0 (Math/sqrt (/ 28.0 age)))))
                baseline (* 45.0 maturity)]
            {:abrams (* baseline (Math/pow 8.0 (- 0.45 wc)))
             :bolomey (* baseline (/ (- (/ wc) 0.5) (- (/ 0.45) 0.5)))}))
        (fit-scaler [rows]
          (let [columns (apply mapv vector rows)
                centers (mapv mean columns)
                scales (mapv (fn [column center]
                               (max 1e-12 (Math/sqrt (mean (map #(square (- % center)) column)))))
                             columns centers)]
            (fn [row] (mapv / (mapv - row centers) scales))))
        (fit-elastic-net [rows targets alpha rho]
          (let [columns (apply mapv vector rows)
                response-mean (mean targets)
                initial [(mapv (constantly 0.0) columns)
                         (mapv #(- % response-mean) targets)]
                ;; 训练特征已中心化，截距为目标均值。
                update-coordinate
                (fn [[weights residuals] j]
                  (let [column (columns j)
                        old-weight (weights j)
                        norm-squared (dot column column)
                        score (+ (dot column residuals) (* old-weight norm-squared))
                        threshold (* 0.5 alpha rho)
                        shrunk (* (Math/signum (double score))
                                  (max 0.0 (- (abs score) threshold)))
                        weight (/ shrunk (+ norm-squared (* 0.5 alpha (- 1.0 rho)) 1e-12))
                        delta (- weight old-weight)]
                    [(assoc weights j weight)
                     (mapv #(- %1 (* delta %2)) residuals column)]))
                [weights _] (reduce update-coordinate initial
                                    (apply concat (repeat 80 (range (count columns)))))]
            {:weights weights
             :predict (fn [row] (+ response-mean (dot weights row)))}))
        (distance-squared [x y] (reduce + (map #(square (- %1 %2)) x y)))
        (fit-rbf-svr [rows targets gamma epsilon penalty]
          (let [kernel (fn [x y] (Math/exp (* (- gamma) (distance-squared x y))))
                gram (mapv (fn [x] (mapv #(kernel x %) rows)) rows)
                n (count rows)
                lambda (/ 1.0 (* penalty n))
                ;; 在核空间做批量次梯度更新，偏置项不参与正则化。
                step (fn [[coefficients bias] iteration]
                       (let [rate (/ 2.0 (Math/sqrt (+ 1.0 (* 0.01 iteration))))
                             directions
                             (mapv (fn [target kernel-row]
                                     (let [error (- target (+ bias (dot coefficients kernel-row)))]
                                       (if (> (abs error) epsilon)
                                         (Math/signum (double error))
                                         0.0)))
                                   targets gram)]
                         [(mapv (fn [coefficient direction]
                                  (+ (* (- 1.0 (* rate lambda)) coefficient)
                                     (* (/ rate n) direction)))
                                coefficients directions)
                          (+ bias (* rate (mean directions)))]))
                [coefficients bias] (reduce step [(vec (repeat n 0.0)) (mean targets)]
                                            (range 800))]
            (fn [row] (+ bias (dot coefficients (map #(kernel row %) rows))))))
        (knn [rows targets k row]
          (->> (map vector rows targets)
               (sort-by (fn [[x _]] (distance-squared row x)))
               (take k)
               (map second)
               mean))]
  (let [samples (vec (for [wc [0.32 0.39 0.46 0.53 0.60 0.67]
                           age [7 14 28 56]
                           nuisance [-1.0 1.0]
                           :let [target (:abrams (empirical-strength wc age))]]
                       [[wc age nuisance] target]))
        holdout? (fn [[wc age]] (and (= age 14) (> wc 0.32)))
        train (filterv (comp complement holdout? first) samples)
        test (filterv (comp holdout? first) samples)
        scale (fit-scaler (mapv first train))
        rows (mapv (comp scale first) train)
        targets (mapv second train)
        ridge (fit-elastic-net rows targets 2.0 0.0)
        lasso (fit-elastic-net rows targets 2.0 1.0)
        elastic-net (fit-elastic-net rows targets 2.0 0.5)
        svr (fit-rbf-svr rows targets 0.15 0.6 50.0)
        regressors {:ridge (:predict ridge)
                    :lasso (:predict lasso)
                    :elastic-net (:predict elastic-net)
                    :knn #(knn rows targets 3 %)
                    :rbf-svr svr}
        rmse (fn [predict]
               (Math/sqrt (mean (map (fn [[row target]] (square (- target (predict (scale row)))))
                                     test))))]
    #:fem-ai.algo.topic3{:reference-mpa (empirical-strength 0.45 28)
                        :at-wc-0.60-mpa (empirical-strength 0.60 28)
                        :lasso-weights (:weights lasso)
                        :elastic-net-weights (:weights elastic-net)
                        :holdout-rmse-mpa (into {} (map (fn [[model predict]] [model (rmse predict)]))
                                                regressors)}))"})

;; **数值实验。** 在 $w_0=0.45$、$f_{28}=45$ MPa 下叠加两种经验曲线。
;; 先检查 28 天曲线在参考点的交点，再比较 $w=0.30$ 和 $w=0.70$ 处的差值。

^{::clerk/visibility {:code :show :result :show} ::clerk/width :wide}
(let [reference-wc 0.45
      reference-mpa 45.0
      rows (vec
            (for [age [3 7 28 90]
                  percent (range 30 71)
                  :let [wc (/ percent 100.0)
                        {:keys [abrams bolomey]}
                        (algo3/abrams-bolomey-fc wc age reference-wc reference-mpa)]
                  [law strength] [["Abrams" abrams] ["Bolomey" bolomey]]]
              {:wc wc :age age :law law :mpa strength}))]
  (v/vl-chart
   {:width "container" :height 300 :data {:values rows}
    :mark {:type "line" :strokeWidth 2.5}
    :encoding {:x {:field "wc" :type "quantitative" :title "水灰比 W/C"
                   :scale {:domain [0.30 0.70]} :axis {:format ".2f"}}
               :y {:field "mpa" :type "quantitative" :title "抗压强度 (MPa)"}
               :color {:field "age" :type "ordinal" :sort [3 7 28 90] :title "龄期 (天)"}
               :strokeDash {:field "law" :type "nominal" :title "经验关系"}
               :tooltip [{:field "wc" :title "水灰比" :type "quantitative" :format ".2f"}
                         {:field "age" :title "龄期 (天)"}
                         {:field "law" :title "经验关系"}
                         {:field "mpa" :title "抗压强度 (MPa)" :type "quantitative" :format ".2f"}]}}))

(v/fea-verification-card
 (merge (specimen-link :compression_2d)
        {:fea-key :compression_2d
         :title "GMP-ISE · 2D 压缩载荷与名义应力"
         :note "压缩载荷换算为名义应力需要初始截面积。此试样作为计算流程示例，不能直接用作混凝土训练标签。"}))

(v/quiz-card
 {:id "t3-d1"
  :title "Day 1 · 随堂自测"
  :question "用同一张混凝土数据库比较 KNN 与 SVR 时，如何处理水灰比和龄期的量纲差异？"
  :options ["用全表均值和标准差转换后，再划分训练折与验证折"
            "在每个训练折拟合标准化器，再用它转换对应验证折"
            "分别在训练折和验证折各拟合一个标准化器"
            "只有水灰比需要标准化，天数可以直接参与欧氏距离"]
  :answer-idx 1
  :explanation "水灰比通常小于 1，龄期却可能跨几十天。统一训练折尺度可防止距离或 RBF 核被天数主导，也避免验证分布进入训练过程。保留原始量纲用于物理读图与误差复核。"})

;; ## Day 2 全天 · 再生骨料与集成回归
;;
;; ### 3.2 再生骨料混凝土（RAC）与 6 大 Boosting / Stacking 集成竞技场
;;
;; 旧砂浆与界面过渡区会改变吸水和传力。固定有效水灰比、龄期与骨料含水状态，
;; 以 $r\in[0,1]$ 表示替代分数，以 $f_{c,0}$ 表示同条件的天然骨料基准强度。
;; 本实验二次曲线在 $r=0,0.5,1$ 时保留基准强度的 $100\%,88\%,78\%$。
;; 在实测数据中应记录吸水率、预湿状态、取代率定义和骨料来源。
;;
;; $$
;; \frac{f_c(r)}{f_{c,0}}=1-0.26r+0.04r^2,\qquad
;; F_m(\mathbf{x})=F_{m-1}(\mathbf{x})+\eta\,h_m(\mathbf{x}).
;; $$
;;
;; Bagging 平均 bootstrap 树；随机森林还在节点随机选候选特征，ExtraTrees
;; 进一步随机化阈值。Boosting 按轮更新：AdaBoost 关注难预测样本，梯度提升按损失
;; 的负梯度拟合下一棵树，平方损失下负梯度就是残差。XGBoost 引入正则化和二阶信息，
;; LightGBM、HistGBDT 使用直方图近似分裂，CatBoost 的有序策略用于控制目标泄漏。
;; Stacking 在真实训练中以折外预测训练融合器；跨来源测试应按骨料来源分组。
;; UCI 天然骨料库与 RAC 库可分别报告性能，再检查跨库迁移误差。
;;
;; $$
;; \mathrm{RMSE}=\sqrt{n^{-1}\sum_i(y_i-\hat y_i)^2},\qquad
;; R^2=1-\frac{\sum_i(y_i-\hat y_i)^2}{\sum_i(y_i-\bar y)^2}.
;; $$

(v/interactive-lab {:id "3.2"
                    :day "专题三 · Day 2 全天"
                    :title "再生骨料混凝土（RAC）与 6 大 Boosting / Stacking 集成竞技场"
                    :kernel "rac_ensemble_boosting"
                    :topic 3
                    :animated? false
                    :lead "再生骨料的吸水率与界面状态都会影响强度。用示例曲线分离取代率和水灰比的作用，再比较并行建树与逐轮修正残差的预测方式。"
                    :formula "\\begin{aligned} \\text{RAC:}\\;& f_c(r)=f_{c,0}\\left(1-0.26r+0.04r^2\\right) \\\\[4pt] \\text{Boosting:}\\;& F_m(\\mathbf{x})=F_{m-1}(\\mathbf{x})+\\eta\\,h_m(\\mathbf{x}) \\end{aligned}"
                    :guide "固定水灰比，把取代率从零调至 100%。峰值和峰后斜率各如何变化？跨骨料来源验证时应如何分组？"
                    :syllabus ["决策树、Bagging、Random Forest 与 ExtraTrees（极端随机树）降方差机制"
             "再生骨料混凝土（RAC）吸水率、旧砂浆界面过渡区特性与数据库预处理"
             "6 大 Boosting 模型演进：AdaBoost / GBDT / XGBoost / LightGBM / CatBoost / HistGBDT"
             "Stacking 多层异质集成融合与 UCI + 再生骨料双库 R² / RMSE 性能横评"]
                    :sliders [["再生骨料取代率 RAC (%)" 0 100 5 50 100]
            ["水灰比 W/C" 0.3 0.65 0.01 0.44 0.56]
            ["标准养护龄期 Age (天)" 3 90 1 28 7]]
                    :code ";; Clojure · 3.2 RAC 残差 GBDT 与折外 Stacking
(letfn [(square [x] (* x x))
        (mean [xs] (/ (reduce + xs) (double (count xs))))
        (dot [xs ys] (reduce + (map * xs ys)))
        (rac-prior [[replacement wc]]
          (* 45.0 (Math/pow 8.0 (- 0.45 wc))
             (+ 1.0 (* -0.26 replacement) (* 0.04 (square replacement)))))
        (fit-prior [samples]
          (let [offset (mean (map (fn [{:keys [row mpa]}] (- mpa (rac-prior row))) samples))]
            (fn [row] (+ offset (rac-prior row)))))
        (leaf-loss [samples]
          (let [center (mean (map second samples))]
            (reduce + (map (fn [[_ residual]] (square (- residual center))) samples))))
        (fit-tree [samples depth]
          (let [leaf (constantly (mean (map second samples)))]
            (if (or (zero? depth) (< (count samples) 4))
              leaf
              (let [splits
                    (for [feature (range (count (ffirst samples)))
                          :let [values (sort (distinct (map #(get-in % [0 feature]) samples)))]
                          [a b] (partition 2 1 values)
                          :let [threshold (* 0.5 (+ a b))
                                left? (fn [row] (<= (row feature) threshold))
                                left (filterv (comp left? first) samples)
                                right (filterv (comp (complement left?) first) samples)]]
                      {:left? left? :left left :right right
                       :loss (+ (leaf-loss left) (leaf-loss right))})
                    {:keys [left? left right]} (first (sort-by :loss splits))]
                (if left?
                  (let [predict-left (fit-tree left (dec depth))
                        predict-right (fit-tree right (dec depth))]
                    (fn [row] (if (left? row) (predict-left row) (predict-right row))))
                  leaf)))))
        (fit-gbdt [samples rounds rate]
          (let [base (mean (map :mpa samples))]
            (reduce (fn [predict _]
                      (let [residuals (mapv (fn [{:keys [row mpa]}] [row (- mpa (predict row))]) samples)
                            tree (fit-tree residuals 2)]
                        (fn [row] (+ (predict row) (* rate (tree row))))))
                    (constantly base) (range rounds))))
        (fit-base-models [samples]
          (let [predict-prior (fit-prior samples)
                predict-gbdt (fit-gbdt samples 28 0.18)]
            (fn [row] [(predict-prior row) (predict-gbdt row)])))
        (fit-meta [oof ridge]
          ;; 两列预测的岭回归正规方程，截距不惩罚。
          (let [[p q] (apply mapv vector (map :predictions oof))
                targets (map :mpa oof)
                p-mean (mean p)
                q-mean (mean q)
                target-mean (mean targets)
                x (mapv #(- % p-mean) p)
                z (mapv #(- % q-mean) q)
                y (mapv #(- % target-mean) targets)
                a (+ ridge (dot x x))
                b (dot x z)
                d (+ ridge (dot z z))
                u (dot x y)
                v (dot z y)
                determinant (- (* a d) (square b))
                w-p (/ (- (* d u) (* b v)) determinant)
                w-q (/ (- (* a v) (* b u)) determinant)]
            (fn [[p q]] (+ target-mean (* w-p (- p p-mean)) (* w-q (- q q-mean))))))
        (rmse [samples predict]
          (Math/sqrt (mean (map (fn [{:keys [row mpa]}] (square (- mpa (predict row)))) samples))))]
  (let [samples (vec (for [source (range 6)
                           replacement [0.0 0.25 0.5 0.75 1.0]
                           wc [0.34 0.43 0.52 0.61]
                           :let [row [replacement (+ wc (* 0.003 source))]
                                 mpa (+ (rac-prior row)
                                        (* (- source 2.5) 0.25)
                                        (* 2.0 replacement (Math/sin (* 8.0 wc))))]]
                       {:source source :row row :mpa mpa}))
        training (filterv #(< (:source %) 4) samples)
        holdout (filterv #(>= (:source %) 4) samples)
        ;; 同来源整组留出，融合器只接触折外基模型预测。
        oof (vec (for [source (range 4)
                       :let [predict (fit-base-models (filterv #(not= source (:source %)) training))]
                       {sample-source :source :keys [row mpa]} training
                       :when (= source sample-source)]
                   {:predictions (predict row) :mpa mpa}))
        meta-predict (fit-meta oof 4.0)
        predict-base (fit-base-models training)
        predict-stack (comp meta-predict predict-base)]
    #:fem-ai.algo.topic3{:holdout-rmse-mpa {:rac-prior (rmse holdout (comp first predict-base))
                                           :gbdt (rmse holdout (comp second predict-base))
                                           :stacking (rmse holdout predict-stack)}
                        :stacking-mpa (predict-stack [0.50 0.44])}))"})

^{::clerk/visibility {:code :show :result :show} ::clerk/width :wide}
(v/vl-chart
 {:width "container" :height 220
  :data {:values (mapv (fn [replacement]
                         {:replacement replacement
                          :mpa (algo3/rac-strength-model 45.0 (/ replacement 100.0))})
                       (range 0 101 5))}
  :mark {:type "line" :point true :color "#107e73"}
  :encoding {:x {:field "replacement" :type "quantitative" :title "再生骨料取代率 (%)"}
             :y {:field "mpa" :type "quantitative" :title "抗压强度 (MPa)"
                 :scale {:zero false}}
             :tooltip [{:field "replacement" :title "取代率 (%)"}
                       {:field "mpa" :title "抗压强度 (MPa)" :type "quantitative" :format ".2f"}]}})

;; **可复算基准。** 沿用 Canvas 的确定性模拟输出。每一列由同一潜在强度加上
;; 预设偏差和扰动产生，算法名称标识这些代理预测。120 条记录的前 60 条用于估计
;; Ridge 融合权重，后 60 条用于计算九个代理和 Stacking 的误差。
;; 此表的排序只适用于本模拟，实验室横评需要重新训练各模型并记录数据划分。

^{::clerk/visibility {:code :show :result :hide}}
(defn- rac-noise [index]
  (let [mask 0xffffffff
        h (bit-and mask (* (inc index) 0x9e3779b1))
        h (bit-and mask (* (bit-xor h (bit-shift-right h 16)) 0x21f0aaad))]
    (/ (bit-xor h (bit-shift-right h 15)) 4294967296.0)))

(defn- average [xs] (/ (reduce + xs) (double (count xs))))
(defn- square [x] (* x x))
(defn- dot [xs ys] (reduce + (map * xs ys)))

^{::clerk/visibility {:code :show :result :hide}}
(defn- ridge-combiner [rows targets]
  (let [columns (apply mapv vector rows)
        centers (mapv average columns)
        centered (mapv (fn [column center] (mapv #(- % center) column)) columns centers)
        variances (mapv #(average (map square %)) centered)
        target-mean (average targets)
        initial [(vec (repeat (count columns) 0.0)) (mapv #(- % target-mean) targets)]
        update-weight (fn [[weights residuals] j]
                        (let [column (centered j)
                              previous (weights j)
                              variance (variances j)
                              covariance (/ (dot column residuals) (count residuals))
                              weight (/ (+ covariance (* previous variance)) (+ variance 0.16))
                              delta (- weight previous)]
                          [(assoc weights j weight)
                           (mapv #(- %1 (* delta %2)) residuals column)]))
        [weights _] (reduce update-weight initial
                            (mapcat (fn [_] (range (count columns))) (range 150)))]
    (fn [row] (+ target-mean (dot weights (mapv - row centers))))))

^{::clerk/visibility {:code :show :result :hide}}
(def
  rac-benchmark
  (let [models [["Bagging" 5.4] ["RF" 4.8] ["ExtraTrees" 4.6]
                ["AdaBoost" 6.3] ["GBDT" 4.35] ["XGBoost" 3.8]
                ["LightGBM" 4.0] ["CatBoost" 3.55] ["HistGBDT" 4.15]]
        observations
        (mapv (fn [i]
                (let [wc (+ 0.30 (* 0.38 (rac-noise (+ i 220))))
                      age (+ 3.0 (* 87.0 (rac-noise (+ i 700))))
                      maturity (/ (Math/log (+ age 1.5)) (Math/log 29.5))
                      base (* (+ (/ 96.0 (Math/pow 3.6 wc))
                                 (* 0.032 (- 380 280)) (* 0.14 12) (* 0.55 5))
                              (+ 0.42 (* 0.58 (min 1.25 maturity))))
                      latent (algo3/rac-strength-model (max 8.0 (min 95.0 base))
                                                       (rac-noise (+ i 983)))
                      actual (+ latent (* 10 (- (rac-noise (+ i 398)) 0.5))
                                       (* 8 (- (rac-noise (+ i 427)) 0.5)))]
                  {:actual actual
                   :predicted (mapv (fn [j [_ amplitude]]
                                      (+ latent
                                         (* 2 amplitude (- (rac-noise (+ (* i 41) (* j 529) 61)) 0.5))
                                         (* (- (mod j 3) 1) 0.16 (- latent 44))))
                                    (range (count models)) models)}))
              (range 120))
        [calibration holdout] (split-at 60 observations)
        stack (ridge-combiner (mapv :predicted calibration) (mapv :actual calibration))
        actual (mapv :actual holdout)
        center (average actual)
        sst (reduce + (map #(square (- % center)) actual))
        names (conj (mapv first models) "Stacking")
        predictions (conj (apply mapv vector (map :predicted holdout))
                          (mapv (comp stack :predicted) holdout))]
    (mapv (fn [model predicted]
            (let [sse (reduce + (map #(square (- %1 %2)) actual predicted))]
              {:model model
               :r2 (- 1.0 (/ sse sst))
               :rmse (Math/sqrt (/ sse (count actual)))}))
          names predictions)))

^{::clerk/visibility {:code :show :result :show}}
(clerk/table
 (clerk/use-headers
  (into [["模型（代理预测）" "留出集 R²" "留出集 RMSE (MPa)"]]
        (map (fn [{:keys [model r2 rmse]}] [model (format "%.3f" r2) (format "%.2f" rmse)]))
        rac-benchmark)))

^{::clerk/visibility {:code :show :result :show} ::clerk/width :wide}
(v/vl-chart
 {:width "container" :height 270 :data {:values rac-benchmark}
  :mark {:type "bar" :cornerRadiusEnd 3 :color "#137d79"}
  :encoding {:x {:field "rmse" :type "quantitative" :title "留出集 RMSE (MPa)"}
             :y {:field "model" :type "nominal" :sort "x" :title nil}
             :tooltip [{:field "model" :title "模型（代理预测）"}
                       {:field "r2" :title "留出集 R²" :type "quantitative" :format ".3f"}
                       {:field "rmse" :title "留出集 RMSE (MPa)" :type "quantitative" :format ".2f"}]}})

(v/fea-verification-card
 (merge (specimen-link :compression_2d)
        {:fea-key :compression_2d
         :title "GMP-ISE · 压缩曲线与等条件对照"
         :note "关注压缩加载过程的刚度变化。要检验再生骨料效应，还需不同取代率的配套试验。"}))

(v/quiz-card
 {:id "t3-d2"
  :title "Day 2 · 随堂自测"
  :question "同一来源的再生骨料做了多个批次。如何评估模型在新来源上的强度误差，并训练 Stacking？"
  :options ["随机拆分同批试样，按测试集 R² 调融合权重"
            "用训练样本的拟合预测训练融合器，再从同来源随机抽取样本测试"
            "按来源留出测试组，并在其余来源内部用分组折外预测训练融合器"
            "把整个数据库的平均强度当作每个来源的独立基准"]
  :answer-idx 2
  :explanation "不同来源的旧砂浆和吸水特性会带来系统偏移。同一来源留在同一分组，测试结果才能反映对新来源的泛化。折外预测让融合器接触到基模型在未见样本上的误差。"})

;; ## Day 3 全天 · 无损估强与模型诊断
;;
;; ### 3.3 无损检测（NDT）MLP 预测、SHAP 可解释性与 Optuna 贝叶斯调参
;;
;; UPV $V$ 由已知路径长度除以首波到时得到（km/s）；回弹值 $R$ 无量纲，
;; 与表面硬度有关。湿度、碳化、耦合状态和测试方向都会改变读数。用同批配对
;; 破坏试验标定 SonReb，或训练小型 MLP（如
;; $\hat y=\mathbf{w}_2^\top\operatorname{ReLU}(W_1\mathbf{x}+b_1)+b_2$）。
;; 权重衰减和早停在训练集内部选择。这里沿用交互实验的教学代理公式。
;;
;; $$
;; \begin{aligned}
;; \hat f &= 37\left(\frac{V}{4.1}\right)^{2.45}
;; \left(\frac{R}{38}\right)^{1.25}
;; \left(\frac{0.48}{w}\right)^{0.42}
;; \left(\frac{t}{28}\right)^{0.12}\,\mathrm{MPa},\\[4pt]
;; R(V;f^\ast) &= 38\left[
;; \frac{f^\ast}{37\,(V/4.1)^{2.45}(0.48/w)^{0.42}(t/28)^{0.12}}
;; \right]^{1/1.25}.
;; \end{aligned}
;; $$
;;
;; 固定 $w,t$ 后，等强度线上较高的 $V$ 对应较低的 $R$。在单背景点
;; $\mathbf{x}_0=(4.1,38,0.48,28)$ 下，$v(S)=f(\mathbf{x}_S,\mathbf{x}_{0,\bar S})$。
;; SHAP 把 $f(\mathbf{x})-f(\mathbf{x}_0)$ 分摊为四个带符号的贡献。将 $|\phi_j|$
;; 在代表性样本上平均可比较全局重要性，背景与相关特征会影响解释。
;;
;; $$
;; \begin{aligned}
;; \phi_j &= \sum_{S\subseteq N\setminus\{j\}}\frac{|S|!(|N|-|S|-1)!}{|N|!}
;; \big[v(S\cup\{j\})-v(S)\big],\\
;; f(\mathbf{x}) &= f(\mathbf{x}_0)+\sum_j\phi_j.
;; \end{aligned}
;; $$
;;
;; TPE 用已完成试验构造较优组密度 $\ell(\theta)$ 和其余组密度 $g(\theta)$，
;; 优先考虑 $\ell(\theta)/g(\theta)$ 较大的候选参数。以固定预算对照网格与随机搜索，
;; 用内层交叉验证误差选择超参数，留出组只用于最终评价。

(v/interactive-lab {:id "3.3"
                    :day "专题三 · Day 3 全天"
                    :title "无损检测（NDT）MLP 预测、SHAP 可解释性与 Optuna 贝叶斯调参"
                    :kernel "ndt_mlp_shap_optuna"
                    :topic 3
                    :animated? false
                    :lead "超声波速与配方共同影响模型预测。Optuna 在训练集内部选择超参数，SHAP 则把单个预测相对背景均值的变化分摊到特征。归因依赖背景样本，不能直接推断因果。"
                    :formula "\\begin{aligned} \\text{SHAP:}\\;& f(\\mathbf{x})=\\mathbb{E}[f(\\mathbf{X})]+\\sum_{j=1}^{p}\\phi_j(\\mathbf{x}) \\\\[4pt] \\text{Optuna TPE:}\\;& \\theta^\\star=\\operatorname*{arg\\,max}_{\\theta}\\frac{\\ell(\\theta)}{g(\\theta)} \\end{aligned}"
                    :guide "降低超声波速时，哪项贡献改变了符号？把基线和所有贡献相加，能否还原预测值？"
                    :syllabus ["MLP 神经网络反向传播、小样本混凝土正则化与防过拟合实践"
             "无损检测（回弹值 + 超声波声速 UPV）与混凝土强度融合建模"
             "SHAP 可解释性分析：全局特征重要性、单样本 Waterfall 瀑布图与特征交互方向"
             "Optuna 贝叶斯优化（TPE 代理模型 + 采集函数）对比 Grid Search / Random Search 调优 SVM/Boosting"]
                    :sliders [["水灰比 W/C" 0.3 0.65 0.01 0.42 0.58]
            ["养护龄期 Age (天)" 3 90 1 28 7]
            ["超声纵波声速 UPV (km/s)" 3.2 4.9 0.05 4.45 3.55]
            ["Optuna 贝叶斯试验轮次" 5 60 1 35 10]]
                    :code ";; Clojure · 3.3 SonReb、MLP、精确 Shapley 与 TPE
(letfn [(square [x] (* x x))
        (mean [xs] (/ (reduce + xs) (double (count xs))))
        (dot [xs ys] (reduce + (map * xs ys)))
        (sonreb [[upv rebound wc age]]
          (* 37.0 (Math/pow (/ upv 4.1) 2.45) (Math/pow (/ rebound 38.0) 1.25)
             (Math/pow (/ 0.48 wc) 0.42) (Math/pow (/ age 28.0) 0.12)))
        (hidden [[upv rebound wc age]]
          (let [velocity (- upv 4.1)
                hardness (/ (- rebound 38.0) 10.0)
                water (* 5.0 (- 0.48 wc))
                maturity (Math/log (/ age 28.0))]
            (mapv #(max 0.0 %) [(+ velocity hardness) (+ water velocity)
                               (- maturity) (+ 0.2 hardness water)])))
        (fit-mlp [samples lambda]
          ;; 固定 ReLU 隐层，训练线性输出层来校正 SonReb 残差。
          (let [features (mapv (comp #(into [1.0] %) hidden first) samples)
                targets (mapv (fn [[row mpa]] (- mpa (sonreb row))) samples)
                columns (apply mapv vector features)
                update-weights
                (fn [weights]
                  (let [errors (mapv #(- (dot weights %1) %2) features targets)
                        gradient (mapv (fn [column] (mean (map * column errors))) columns)
                        penalty (assoc (mapv #(* lambda %) weights) 0 0.0)]
                    (mapv #(- %1 (* 0.15 (+ %2 %3))) weights gradient penalty)))
                weights (nth (iterate update-weights [0.0 0.0 0.0 0.0 0.0]) 160)]
            (fn [row] (+ (sonreb row) (dot weights (into [1.0] (hidden row)))))))
        (shapley [predict background row]
          (let [n (count row)
                features (range n)
                masks (range (bit-shift-left 1 n))
                values (mapv (fn [mask]
                               (predict (mapv #(if (bit-test mask %) (row %) (background %)) features)))
                             masks)
                factorials (vec (reductions *' 1 (range 1 (inc n))))]
            {:baseline (values 0)
             :contributions
             (mapv (fn [j]
                     (reduce + (for [mask masks :when (not (bit-test mask j))
                                     :let [size (Long/bitCount mask)
                                           weight (/ (* (factorials size) (factorials (- n size 1)))
                                                     (factorials n))]]
                                 (* weight (- (values (bit-set mask j)) (values mask))))))
                   features)}))
        (parzen [candidates observations]
          ;; 固定带宽高斯核，离散归一化，并用均匀底密度避免零概率。
          (let [masses (mapv (fn [x]
                               (+ 0.01 (mean (map #(Math/exp (* -0.5 (square (/ (- x %) 0.55))))
                                                  observations))))
                             candidates)
                total (reduce + masses)]
            (mapv #(/ % total) masses)))
        (tpe-suggest [grid trials uniforms]
          (let [ranked (sort-by :validation-mse trials)
                [better rest-trials] (split-at (max 2 (quot (count trials) 3)) ranked)
                tried (set (map :log-lambda trials))
                candidates (filterv (complement tried) grid)
                l (parzen candidates (map :log-lambda better))
                g (parzen candidates (map :log-lambda rest-trials))
                cumulative (vec (reductions + l))
                drawn (map (fn [u]
                             (or (first (keep-indexed #(when (> %2 u) %1) cumulative))
                                 (dec (count candidates))))
                           uniforms)
                best (apply max-key #(/ (l %) (g %)) drawn)]
            (candidates best)))]
  (let [samples (vec (for [upv [3.6 3.9 4.2 4.5 4.8]
                           rebound [31.0 36.0 41.0]
                           age [7.0 28.0 56.0]
                           :let [wc (+ 0.38 (* 0.02 (mod (+ (long rebound) (long age)) 5)))
                                 row [upv rebound wc age]
                                 mpa (+ (sonreb row) (* 3.0 (max 0.0 (+ (- upv 4.1) (* 5.0 (- 0.48 wc)))))
                                        (* -0.8 (max 0.0 (Math/log (/ 28.0 age)))))]]
                       [row mpa]))
        validation? (fn [[[upv _ _ _] _]] (= 3.9 upv))
        training (filterv (complement validation?) samples)
        validation (filterv validation? samples)
        evaluate (fn [log-lambda]
                   (let [predict (fit-mlp training (Math/pow 10.0 log-lambda))]
                     {:log-lambda log-lambda
                      :validation-mse (mean (map (fn [[row mpa]] (square (- mpa (predict row))))
                                                 validation))}))
        grid (mapv #(/ % 4.0) (range -16 5))
        ;; 固定伪随机序列保证采样可复算。
        uniforms (map #(/ % 2147483647.0)
                      (rest (iterate #(mod (* 16807 %) 2147483647) 17)))
        trials (reduce (fn [history draws] (conj history (evaluate (tpe-suggest grid history draws))))
                       (mapv evaluate [-4.0 -2.0 -1.0 1.0])
                       (take 6 (partition 12 uniforms)))
        best (apply min-key :validation-mse trials)
        predict (fit-mlp samples (Math/pow 10.0 (:log-lambda best)))
        row [4.45 41.0 0.42 7.0]
        {:keys [baseline contributions]} (shapley predict [4.1 38.0 0.48 28.0] row)]
    #:fem-ai.algo.topic3{:sonreb-mpa (sonreb row)
                        :mlp-mpa (predict row)
                        :baseline-mpa baseline
                        :shapley-mpa (zipmap [:upv :rebound :wc :age] contributions)
                        :reconstructed-mpa (+ baseline (reduce + contributions))
                        :tpe-trials trials
                        :best-trial best}))"})

^{::clerk/visibility {:code :show :result :show} ::clerk/width :wide}
(let [wc 0.42
      age 28
      observed-range [20 60]
      rows (vec
            (for [target [30 40 50]
                  step (range 64 99)
                  :let [upv (/ step 20.0)
                        strength-at-38 (algo3/sonreb-fc upv 38.0 wc age)
                        rebound (* 38.0 (Math/pow (/ target strength-at-38) (/ 1.0 1.25)))]
                  :when (<= (first observed-range) rebound (second observed-range))]
              {:upv upv :rebound rebound :target target}))]
  (v/vl-chart
   {:width "container" :height 250 :data {:values rows}
    :mark {:type "line" :strokeWidth 2.5}
    :encoding {:x {:field "upv" :type "quantitative" :title "UPV (km/s)"
                   :scale {:domain [3.2 4.9]}}
               :y {:field "rebound" :type "quantitative" :title "等强度所需回弹值"
                   :scale {:domain [20 60]}}
               :color {:field "target" :type "ordinal" :title "目标强度 (MPa)"}
               :tooltip [{:field "target" :title "目标 (MPa)"}
                         {:field "upv" :title "UPV (km/s)" :type "quantitative" :format ".2f"}
                         {:field "rebound" :title "回弹值" :type "quantitative" :format ".1f"}]}}))

;; **单点归因。** 对 $V=4.45$ km/s、$R=41$、$w=0.42$、$t=7$ 天，
;; 用 16 个子集精确计算贡献。将条形图的带符号数值加到 37 MPa 基线上；
;; 题例的短龄期产生负贡献，其他读数可同时抬高预测。

^{::clerk/visibility {:code :show :result :show} ::clerk/width :wide}
(let [background [[4.1 38.0 0.48 28.0]]
      observed [4.45 41.0 0.42 7.0]
      features ["UPV" "回弹值" "水灰比" "龄期"]
      predict (fn [[upv rebound wc age]] (algo3/sonreb-fc upv rebound wc age))
      {:keys [base-value values]} (algo3/exact-shap-values predict observed background)
      rows (mapv (fn [feature contribution]
                   {:feature feature :mpa contribution :magnitude (abs contribution)
                    :direction (if (neg? contribution) "降低预测" "提高预测")})
                 features values)
      prediction (predict observed)
      reconstruction (reduce + base-value values)]
  (v/vl-chart
   {:width "container" :height 185 :data {:values rows}
    :title (format "基线 %.2f MPa → 贡献重构 %.2f MPa（直接预测 %.2f MPa）"
                   base-value reconstruction prediction)
    :mark {:type "bar" :cornerRadiusEnd 3}
    :encoding {:y {:field "feature" :type "nominal"
                   :sort {:field "magnitude" :order "descending"} :title nil}
               :x {:field "mpa" :type "quantitative" :title "SHAP 贡献 (MPa)"}
               :color {:field "direction" :type "nominal" :title nil
                       :scale {:domain ["降低预测" "提高预测"] :range ["#b9473d" "#137d79"]}}
               :tooltip [{:field "feature" :title "特征"}
                         {:field "mpa" :title "SHAP 贡献 (MPa)" :type "quantitative" :format "+.2f"}]}}))

;; 原视觉教材的关联键为 :bayesian_al，其配图使用 :biaxial_3d。
;; 下表保留原主动学习结果，实体卡对照记录推荐的 MT2.0 异形试样。
;; 许用值更新关注补测后减少材料参数不确定性；TPE 关注寻找验证误差较低的模型参数。

(when-let [active-learning (:bayesian_al (gmp/load-bundle))]
  (clerk/table
   (clerk/use-headers
    [["GMP-ISE 主动补测记录" "实算结果"]
     ["材料" (:material_id active-learning)]
     ["A-Basis 先验 → 后验 (MPa)"
      (str (:prior_a_basis_mpa active-learning) " → " (:posterior_a_basis_mpa active-learning))]
     ["区间收窄 (%)" (:ci_reduction_pct active-learning)]
     ["下一次试验建议" (:recommended_next_test active-learning)]])))

(v/fea-verification-card
 (merge (specimen-link :mt20_notch)
        {:fea-key :mt20_notch
         :title "GMP-ISE · MT2.0 异形试样与主动补测"
         :note "比较后验区间与下一次试验推荐。材料许用值的主动补测与预测模型的超参数优化使用不同目标。 上方实算记录给出 MT2.0 异形试样的补测建议。"}))

(v/quiz-card
 {:id "t3-d3"
  :title "Day 3 · 随堂自测"
  :question "某点 UPV 的 SHAP 贡献为 −4 MPa。在本节固定背景下应怎样读这个数？"
  :options ["UPV 测错了 4 km/s"
            "现场提高 UPV 一定会把实际强度提高 4 MPa"
            "UPV 对所有配合比的影响都相同"
            "相对于所选背景，UPV 特征分到 −4 MPa；基线加上所有贡献等于该点预测"]
  :answer-idx 3
  :explanation "SHAP 分摊模型输出，单位与输出一致。改换背景或考虑 UPV 与含水率的相关性，贡献可能变化。Optuna 应优化训练集内部验证误差，SHAP 则解释最终模型的预测。"})

;; ## Day 4 上午 · 雷达缺陷识别与水化热
;;
;; ### 3.4 探地雷达 1D-CNN 缺陷识别、微观 2D-CNN 与水化热 LSTM
;;
;; 探地雷达记录电磁回波。均匀介质中，探头在测线位置 $x$、点反射体位于
;; $(x_0,d)$ 时，双程走时由路径长度和电磁波速 $v$ 决定。这里采用同点发射与
;; 接收的近似，忽略天线间距；深度与介电常数变化都能移动顶点到时。
;;
;; $$
;; t(x)=\frac{2}{v}\sqrt{d^2+(x-x_0)^2},\qquad
;; t(x_0)=2d/v,\qquad v\approx c_0/\sqrt{\varepsilon_r}.
;; $$
;;
;; 1D-CNN 在 A-scan 的时间窗口提取回波局部形状；
;; $a[n]=\operatorname{ReLU}(\sum_k w[k]s[n-k]+b)$。
;; 2D-CNN 在微观切片上沿两个空间方向共享卷积权重，再用池化聚合孔隙或骨料纹理。
;; 把同一构件或同一切片的邻近窗口放在同一个训练或测试组，避免重复纹理泄漏。
;;
;; 水化热源使混凝土升温，内部温度取决于产热及与边界的热交换。
;; 下例用指数形式描述绝热温升。$\Delta T_\infty$ 是最终温升，$\tau$ 为以小时计
;; 的时间常数；真实非绝热构件可出现温峰与冷却，温度历史可用 LSTM 建模。
;; 按时间切分训练与测试，分别比较升温、峰值和降温阶段误差。
;;
;; $$
;; \begin{aligned}
;; \rho c_p\,\partial_t T &= \nabla\cdot(k\nabla T)+\dot q_{\mathrm{hyd}},\\
;; T_{\mathrm{ad}}(t) &= T_0+\Delta T_\infty(1-e^{-t/\tau}),\\
;; \mathbf{c}_t &= \mathbf{f}_t\odot\mathbf{c}_{t-1}
;; +\mathbf{i}_t\odot\tilde{\mathbf{c}}_t.
;; \end{aligned}
;; $$

(v/interactive-lab {:id "3.4"
                    :day "专题三 · Day 4 上午"
                    :title "探地雷达 1D-CNN 缺陷识别、微观 2D-CNN 与水化热 LSTM"
                    :kernel "gpr_radar_cnn_lstm"
                    :topic 3
                    :animated? false
                    :lead "雷达缺陷识别关心回波出现的局部时间窗，水化热预测则依赖较长的温度历史。前者用一维卷积提取局部模式，后者用 LSTM 门控记忆累积信息。"
                    :formula "\\begin{aligned} \\text{1D-CNN:}\\;& a[n]=\\operatorname{ReLU}\\!\\left(\\sum_k w[k]\\,s[n-k]\\right) \\\\[4pt] \\text{LSTM:}\\;& c_t=f_t\\odot c_{t-1}+i_t\\odot\\tilde{c}_t \\end{aligned}"
                    :guide "增加空洞反射强度，卷积激活峰移位了吗？对比温升与降温阶段的误差，哪一段更需要长时记忆？"
                    :syllabus ["深度学习基础与 Clojure 卷积、激活和显式梯度"
             "1D-CNN 处理探地雷达（GPR）电磁波信号表征钢筋与内部空洞缺陷"
             "2D-CNN 图像卷积池化原理（MNIST 入门 → 混凝土微观孔隙/骨料图像表征）"
             "RNN 与 LSTM 门控记忆单元处理大体积混凝土水化热长时温度序列预测"]
                    :sliders [["钢筋保护层深度 (cm)" 8 28 1 16 24]
            ["内部空洞缺陷强度" 0.0 1.0 0.05 0.65 0.0]
            ["浇筑环境温度 (°C)" 10 35 1 22 32]]
                    :code ";; Clojure · 3.4 GPR 双程走时、CNN、Grad-CAM 与水化热 LSTM
(letfn [(dot [xs ys] (reduce + (map * xs ys)))
        (relu [x] (max 0.0 x))
        (sigmoid [x] (/ 1.0 (+ 1.0 (Math/exp (- x)))))
        (gpr-time-ns [x center depth relative-permittivity]
          (let [velocity (/ 0.299792458 (Math/sqrt relative-permittivity))]
            (/ (* 2.0 (Math/hypot (- x center) depth)) velocity)))
        (echo-activations [trace weights]
          (let [radius (quot (count weights) 2)
                padded (concat (repeat radius 0.0) trace (repeat radius 0.0))]
            (mapv #(relu (dot weights %)) (partition (count weights) 1 padded))))
        (conv2d [image kernel]
          (let [height (count kernel)
                width (count (first kernel))]
            (mapv (fn [rows]
                    (apply mapv (fn [& windows] (relu (reduce + (map dot kernel windows))))
                           (map #(partition width 1 %) rows)))
                  (partition height 1 image))))
        (grad-cam [image kernels class-weights]
          ;; 卷积 → ReLU → 全局平均池化 → 线性类得分。
          (let [activations (mapv #(conv2d image %) kernels)
                channels (mapv #(vec (mapcat identity %)) activations)
                patch-count (count (first channels))
                score (dot class-weights (map #(/ (reduce + %) patch-count) channels))
                ;; 每个空间位置的类得分梯度为 w_k / patch-count。
                channel-weights (mapv #(/ % patch-count) class-weights)
                heatmap (apply mapv (fn [& rows]
                                      (apply mapv (fn [& pixels] (relu (dot channel-weights pixels))) rows))
                               activations)]
            {:class-score score :heatmap heatmap}))
        (lstm-step [[cell hidden] [heat-input ambient-offset]]
          ;; 单单元 LSTM，输入为归一化热源和环境温差，权重固定。
          (let [inputs [heat-input ambient-offset hidden]
                forget (sigmoid (+ 1.7 (dot [0.2 0.3 0.6] inputs)))
                input (sigmoid (+ 0.3 (dot [1.2 0.0 0.2] inputs)))
                output (sigmoid (+ 0.8 (dot [0.3 0.2 0.4] inputs)))
                candidate (Math/tanh (dot [1.1 0.35 0.15] inputs))
                next-cell (+ (* forget cell) (* input candidate))]
            [next-cell (* output (Math/tanh next-cell))]))]
  (let [time-ns (fn [x] (gpr-time-ns x 0.60 0.16 12.96))
        dt-ns 0.2
        times (mapv #(* dt-ns %) (range 60))
        template [-0.3 0.25 1.0 0.25 -0.3]
        echo-samples (zipmap (range -2 3) template)
        arrivals [[1.0 (Math/round (/ (time-ns 0.60) dt-ns))]
                  [0.45 (Math/round (/ 7.2 dt-ns))]]
        trace (mapv (fn [n] (reduce + (for [[scale center] arrivals]
                                        (* scale (get echo-samples (- n center) 0.0)))))
                    (range (count times)))
        activations (echo-activations trace template)
        peak (apply max-key activations (range (count activations)))
        image [[0.8 0.8 0.7 0.7]
               [0.8 0.1 0.2 0.7]
               [0.7 0.2 0.1 0.8]
               [0.7 0.7 0.8 0.8]]
        filters [[[1.0 -1.0] [1.0 -1.0]]
                 [[1.0 1.0] [-1.0 -1.0]]]
        hours (range 0 73 6)
        inputs (mapv (fn [hour] [(Math/exp (- (/ hour 16.0))) -0.1]) (rest hours))
        states (reductions lstm-step [0.0 0.0] inputs)]
    #:fem-ai.algo.topic3{:gpr-hyperbola-ns (mapv (fn [x] [x (time-ns x)]) [0.2 0.4 0.6 0.8 1.0])
                        :cnn-peak-ns (times peak)
                        :microstructure-grad-cam (grad-cam image filters [1.2 0.7])
                        :hydration-hour-and-celsius
                        (mapv (fn [hour [_ hidden]] [hour (+ 22.0 (* 45.0 hidden))]) hours states)}))"})

^{::clerk/visibility {:code :show :result :show} ::clerk/width :wide}
(let [velocity-m-per-ns (/ 1.0 12.0)
      center-m 0.60
      rows (vec (for [depth-cm [8 16 24]
                      step (range 121)
                      :let [x (/ step 100.0)
                            depth-m (/ depth-cm 100.0)]]
                  {:x x :depth depth-cm
                   :time (algo3/gpr-hyperbola-time x center-m depth-m velocity-m-per-ns)}))]
  (v/vl-chart
   {:width "container" :height 275 :data {:values rows}
    :mark {:type "line" :strokeWidth 2.5}
    :encoding {:x {:field "x" :type "quantitative" :title "测线位置 (m)"}
               :y {:field "time" :type "quantitative" :title "双程走时 (ns)"
                   :scale {:reverse true :zero false}}
               :color {:field "depth" :type "ordinal" :title "保护层深度 (cm)"}
               :tooltip [{:field "x" :title "测线位置 (m)" :type "quantitative" :format ".2f"}
                         {:field "depth" :title "深度 (cm)"}
                         {:field "time" :title "双程走时 (ns)" :type "quantitative" :format ".2f"}]}}))

;; **读图。** 走时轴向下递增。$d=0.16$ m 时顶点为 3.84 ns；
;; 若把相同的到时解释为更高波速，则反演深度也更大。
;; 绝热温升达到最终温升约 63% 的时刻为 $t=\tau$。将两条初温曲线与上方
;; Canvas 中的散热曲线对读，比较终值与温峰的含义。

^{::clerk/visibility {:code :show :result :show} ::clerk/width :wide}
(let [rise-c 57.0
      tau-hours 16.0
      rows (vec (for [initial-c [22 32]
                      hour (range 0 121)]
                  {:hour hour :initial initial-c
                   :temp (+ initial-c (* rise-c (- 1.0 (Math/exp (- (/ hour tau-hours))))))}))]
  (v/vl-chart
   {:width "container" :height 240 :data {:values rows}
    :mark {:type "line" :strokeWidth 2.5}
    :encoding {:x {:field "hour" :type "quantitative" :title "浇筑后时间 (h)"}
               :y {:field "temp" :type "quantitative" :title "绝热温度 (°C)" :scale {:zero false}}
               :color {:field "initial" :type "ordinal" :title "初温 (°C)"}
               :tooltip [{:field "hour" :title "时间 (h)"}
                         {:field "initial" :title "初温 (°C)"}
                         {:field "temp" :title "绝热温度 (°C)" :type "quantitative" :format ".1f"}]}}))

(v/fea-verification-card
 (merge (specimen-link :thermal_3d)
        {:fea-key :thermal_3d
         :title "GMP-ISE · 三维热力试样的温度梯度"
         :note "热力试样展示温度梯度。训练水化热模型还需要混凝土传感器的温度时间序列。"}))

;; ## Day 4 下午 · 弹性波与 PINN 反演
;;
;; ### 3.5 混凝土弹性波动方程 PINN 与内部缺陷波速无损反演
;;
;; 在均匀各向同性线弹性体中，三维体波纵波与剪切波的速度依赖 $E$、泊松比
;; $\nu$ 和密度 $\rho$。下式的 $E$ 用 Pa，$\rho$ 用 kg/m³，结果为 m/s。
;; 细杆长波近似下的纵向速度为 $c_{\mathrm{rod}}=\sqrt{E/\rho}$。
;;
;; $$
;; \begin{aligned}
;; c_P &= \sqrt{\frac{E(1-\nu)}{\rho(1+\nu)(1-2\nu)}}, &
;; c_S &= \sqrt{\frac{E}{2\rho(1+\nu)}},\\[4pt]
;; t_{PP} &= \frac{2d}{c_P}, &
;; t_{PS} &= \frac{d}{c_P}+\frac{d}{c_S}.
;; \end{aligned}
;; $$
;;
;; 在同址脉冲回波近似下，首个 P→P 走时编码反射面的距离；斜入射时可能存在模式
;; 转换。诊断图用相同长度的 P、S 回程展示时间尺度，真实 P→S 路径还取决于角度
;; 与界面条件。若反射面前有长度 $\ell$ 的低速材料，则
;; $t_{PP}=2[(d-\ell)/c_P+\ell/c_{P,\mathrm{low}}]$。空气空洞的前表面产生回波；
;; 这里的低速层代表反射面前的蜂窝区。
;;
;; 交互实验采用标量近似。对于变模量的一维杆，守恒形式
;; $\rho u_{tt}=\partial_x(E(x)\,u_x)$ 还包含模量的空间梯度；材料界面可分别
;; 约束位移与法向应力。PINN 可用独立的网络表示位移与正波速，在配点求 PDE
;; 残差，并结合边界、初始脉冲与多测点记录反演。
;;
;; $$
;; \begin{aligned}
;; \mathcal{L} &= \lambda_{\mathrm{wave}}\operatorname{MSE}
;; \big(u_{tt}-c_\theta^2 u_{xx}\big)
;; +\lambda_{\mathrm{BC}}\mathcal{L}_{\mathrm{BC}}
;; +\lambda_{\mathrm{IC}}\mathcal{L}_{\mathrm{IC}}\\
;; &\quad +\lambda_{\mathrm{obs}}\operatorname{MSE}
;; \big(u_\theta(x_s,t)-u_{\mathrm{obs}}(x_s,t)\big).
;; \end{aligned}
;; $$

(v/interactive-lab {:id "3.5"
                    :day "专题三 · Day 4 下午"
                    :title "混凝土弹性波动方程 PINN 与内部缺陷波速无损反演"
                    :kernel "concrete_wave_pinn"
                    :topic 3
                    :animated? true
                    :lead "用一维标量波近似研究缺陷定位。低速区会改变回波走时，位移网络与波速网络可通过方程残差联合训练。单个测点的走时可能同时受缺陷深度和速度影响。"
                    :formula "\\begin{aligned} \\text{Wave equation:}\\;& \\frac{\\partial^2 u}{\\partial t^2}-c^2(x)\\,\\frac{\\partial^2 u}{\\partial x^2}=0 \\\\[4pt] \\text{PINN:}\\;& c_\\theta(x)\\approx c(x)=\\sqrt{\\frac{E(x)}{\\rho}} \\end{aligned}"
                    :guide "移动缺陷并比较反射到时。若只保留一个传感器，怎样区分传播距离增加与波速降低？"
                    :syllabus ["PINNs 核心思想回顾：数据驱动模型 vs. 物理约束波动方程模型"
             "波动方程 PINN 复合损失构造：PDE 残差 + 边界条件 + 初始脉冲条件 + 表面传感器观测"
             "混凝土细杆近似下的纵波波速 c = √(E/ρ) 与密实度、蜂窝、空洞缺陷的物理映射"
             "基于波场观测反演非均匀波速场 c(x) 实现无损内部成像与工程论文图表表达"]
                    :sliders [["内部蜂窝缺陷位置 x/L" 0.3 0.75 0.01 0.55 0.38]
            ["缺陷区模量折减 (%)" 10 75 1 55 20]
            ["波动 PDE 残差权重 λ_wave" 0.05 2.0 0.05 1.0 0.1]]
                    :code ";; Clojure · 3.5 混凝土 P/S 波速、二维 FDTD 与 PINN 残差
(letfn [(square [x] (* x x))
        (wave-speeds [youngs-gpa poisson density]
          (let [specific-modulus (/ (* 1e9 youngs-gpa) density)]
            {:p (Math/sqrt (/ (* specific-modulus (- 1.0 poisson))
                             (* (+ 1.0 poisson) (- 1.0 (* 2.0 poisson)))))
             :s (Math/sqrt (/ specific-modulus (* 2.0 (+ 1.0 poisson))))}))
        (fdtd-step [previous current speed dx dt]
          (let [courant-squared (square (/ (* speed dt) dx))
                last-row (dec (count current))
                last-col (dec (count (first current)))]
            (assert (<= courant-squared 0.5))
            (mapv (fn [i row]
                    (mapv (fn [j center]
                            (if (or (zero? i) (zero? j) (= i last-row) (= j last-col))
                              0.0
                              (let [stencil (- (+ (get-in current [(dec i) j])
                                                  (get-in current [(inc i) j])
                                                  (row (dec j)) (row (inc j)))
                                               (* 4.0 center))]
                                (+ (* 2.0 center) (- (get-in previous [i j]))
                                   (* courant-squared stencil)))))
                          (range) row))
                  (range) current)))
        (pinn-residual [neurons speed [x y t]]
          ;; u(x,y,t) = Σ amplitude · tanh(kx·x + ky·y + kt·t + bias)。
          ;; 二阶导数为 tanh''(z) 乘对应输入权重的平方。
          (abs (reduce + (for [{:keys [amplitude kx ky kt bias]} neurons
                               :let [h (Math/tanh (+ (* kx x) (* ky y) (* kt t) bias))
                                     second-derivative (* -2.0 h (- 1.0 (square h)))]]
                           (* amplitude second-derivative
                              (- (square kt) (* (square speed) (+ (square kx) (square ky)))))))))]
  (let [{:keys [p s]} (wave-speeds 34.0 0.20 2400.0)
        dx 0.02
        dt 2e-6
        pulse [[0.0 0.0 0.0 0.0 0.0]
               [0.0 0.0 0.0 0.0 0.0]
               [0.0 0.0 1.0 0.0 0.0]
               [0.0 0.0 0.0 0.0 0.0]
               [0.0 0.0 0.0 0.0 0.0]]
        ;; 初速度为零时，首步增量为 (dt²/2)·u_tt。
        first-step (mapv (fn [initial trial] (mapv #(* 0.5 (+ %1 %2)) initial trial))
                         pulse (fdtd-step pulse pulse p dx dt))
        later-step (fdtd-step pulse first-step p dx dt)
        neurons (mapv (fn [[amplitude kx ky bias]]
                        {:amplitude amplitude :kx kx :ky ky :bias bias
                         :kt (* (- p) (Math/hypot kx ky))})
                      [[1.0 11.0 0.0 0.2] [0.4 6.0 8.0 -0.1]])
        points [[0.02 0.03 5e-6] [0.04 0.05 10e-6] [0.06 0.02 15e-6]]]
    #:fem-ai.algo.topic3{:p-m-per-s p :s-m-per-s s
                        :fdtd-courant (* p (/ dt dx))
                        :fdtd-u-at-2dt later-step
                        :pinn-absolute-residual (mapv #(pinn-residual neurons p %) points)
                        :pinn-residual-at-lower-speed (mapv #(pinn-residual neurons (* 0.9 p) %) points)}))"})

^{::clerk/visibility {:code :show :result :show}}
(let [youngs-pa 34e9
      density-kg-m3 2400.0
      {:keys [vp vs]} (algo3/elastic-wave-speeds youngs-pa 0.20 density-kg-m3)
      measured-us 180.0]
  {:p-m-per-s vp :s-m-per-s vs
   :rod-m-per-s (Math/sqrt (/ youngs-pa density-kg-m3))
   :void-depth-m-from-pp (* 0.5 vp measured-us 1e-6)})

^{::clerk/visibility {:code :show :result :show} ::clerk/width :wide}
(let [{:keys [vp vs]} (algo3/elastic-wave-speeds 34e9 0.20 2400.0)
      low-vp (:vp (algo3/elastic-wave-speeds (* 0.45 34e9) 0.20 2400.0))
      low-layer-m 0.06
      rows (vec
            (for [centimeters (range 10 61)
                  :let [depth (/ centimeters 100.0)]
                  [echo seconds] [["P→P，同质" (/ (* 2 depth) vp)]
                                  ["P→P，含低速层" (* 2 (+ (/ (- depth low-layer-m) vp)
                                                             (/ low-layer-m low-vp)))]
                                  ["P→S，等路径估计" (+ (/ depth vp) (/ depth vs))]]]
              {:depth centimeters :echo echo :time (* 1e6 seconds)}))]
  (v/vl-chart
   {:width "container" :height 265 :data {:values rows}
    :mark {:type "line" :strokeWidth 2.5}
    :encoding {:x {:field "depth" :type "quantitative" :title "反射面深度 (cm)"
                   :scale {:domain [10 60]}}
               :y {:field "time" :type "quantitative" :title "估计回波到时 (µs)"}
               :color {:field "echo" :type "nominal" :title "传播路径"}
               :tooltip [{:field "echo" :title "传播路径"}
                         {:field "depth" :title "深度 (cm)"}
                         {:field "time" :title "回波到时 (µs)" :type "quantitative" :format ".2f"}]}}))

;; **判读。** 沿同一条到时水平线读出不同假设下的深度。若忽略反射面前的低速层，
;; 同质模型会将较迟的 P→P 回波解释为更深的反射面。透射 UPV 可独立约束背景波速，
;; 多个偏移距的回波可为定位再提供几何约束。

(v/fea-verification-card
 (merge (specimen-link :senb_fracture)
        {:fea-key :senb_fracture
         :title "GMP-ISE · SENB 三点弯曲试样的裂尖场"
         :note "三点弯试样展示裂尖附近的局部场。反演波速时还需独立的动态观测，静态弯曲曲线不能替代回波。"}))

(v/quiz-card
 {:id "t3-d4"
  :title "Day 4 · 随堂自测"
  :question "雷达或超声的单点反射到时变晚。准备给 CNN 标注缺陷深度，或用 PINN 反演位置时，哪种补充数据最有用？"
  :options ["独立测量各自的传播速度，并采集多个探头偏移距的回波"
            "只增加同一条波形的采样点数"
            "只提高 CNN 层数或 PINN 的方程残差权重"
            "在波速未知时直接把幅值换算为深度"]
  :answer-idx 0
  :explanation "一条走时同时约束速度与路径长度。GPR 使用电磁波速，超声使用弹性波速。独立测速、多位置回波和已知边界能增加可辨识性，进而改善深度标签和 PINN 的反演。"})
