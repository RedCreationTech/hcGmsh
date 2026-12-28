(ns user
  (:require [fem-ai.algo.dispatch :as dispatch]
            [nextjournal.clerk :as clerk])
  (:import [java.net BindException]))

(def ^:private course
  {:index "notebooks/index.clj"
   :paths ["notebooks/*.clj"]})

(defn start-clerk! [& [{:keys [port browse?] :or {port 7777 browse? false}}]]
  (let [clerk-server (clerk/serve! (assoc course :port port :browse? browse?
                                         :watch-paths ["notebooks" "src"]))]
    (try
      (dispatch/start-compute-server!)
      (catch BindException _
        (binding [*out* *err*]
          (println "Compute port already in use at" (dispatch/compute-url)))))
    clerk-server))

(defn stop-clerk! []
  (try
    (clerk/halt!)
    (finally (dispatch/stop-compute-server!))))

(defn build-static! []
  (clerk/build! (assoc course :package :directory :out-path "public/build"
                       :browse? false)))
