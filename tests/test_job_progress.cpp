#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>
#include <iostream>

#include "gmp/JobProgress.h"

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  int failures = 0;
  auto expect = [&](bool ok, const char* label) {
    if (!ok) { std::cerr << "FAIL: " << label << '\n'; ++failures; }
  };
  const auto from_json = [](const char* json) {
    return QJsonDocument::fromJson(json).object().toVariantMap();
  };
  auto d = gmp::job_progress_display(from_json(
      R"({"percent":null,"step_current":35,"step_total":null,"time_current":0.07,"time_total":null})"));
  expect(!d.percent && d.step && *d.step == 35 && d.time && *d.time == 0.07,
         "null totals retain known progress");
  expect(d.text == "step 35  ·  进度未知  ·  t=0.07", "null values never become zero");
  d = gmp::job_progress_display(from_json(
      R"({"percent":0,"step_current":0,"step_total":0,"time_current":0,"time_total":0})"));
  expect(d.percent && *d.percent == 0 && d.step && *d.step == 0 &&
             d.time && *d.time == 0 && d.text == "step 0/0  ·  0.0%  ·  t=0/0",
         "actual zeros remain known");
  d = gmp::job_progress_display(from_json(
      R"({"percent":null,"step_current":null,"step_total":100,"time_current":null,"time_total":20})"));
  expect(!d.percent && !d.step && !d.time && d.text == "step ?/100  ·  进度未知  ·  t=?/20",
         "known totals survive unknown current values");
  d = gmp::job_progress_display(from_json(R"({"percent":null,"step_current":null,"time_current":null})"));
  expect(!d.percent && !d.step && !d.time && d.text == "进度未知", "all unknown");
  d = gmp::job_progress_display(from_json(
      R"({"percent":55.3,"step_current":398,"step_total":400,"time_current":0.553326,"time_total":1})"));
  expect(d.percent && *d.percent == 55.3 && d.step && *d.step == 398 &&
             d.text == "step 398/400  ·  55.3%  ·  t=0.553326/1", "known values");
  expect(!gmp::job_number(from_json(R"({"cpu_percent":null})"), "cpu_percent"),
         "null optional resource");
  expect(!gmp::job_step(from_json(R"({"step_current":1.5})"), "step_current"),
         "fractional step rejected");
  d = gmp::job_progress_display(from_json(
      R"({"percent":12.5,"step_current":2,"time_current":-0.25,"time_total":0})"));
  expect(d.time && *d.time == -0.25 &&
             d.text == "step 2  ·  12.5%  ·  t=-0.25/0",
         "physical time can cross zero");
  d = gmp::job_progress_display(from_json(
      R"({"time_current":-2,"time_total":-1})"));
  expect(d.time && *d.time == -2 && d.text == "进度未知  ·  t=-2/-1",
         "negative physical time total is retained");
  expect(gmp::job_parallel_display(from_json(
             R"({"process_count":4,"logical_cores_used":null})")) == "4 MPI ranks",
         "unknown cores are omitted");
  expect(gmp::job_parallel_display(from_json(
             R"({"process_count":4,"logical_cores_used":0})")) == "4 MPI ranks (0 cores)",
         "actual zero cores remains known");
  expect(gmp::job_parallel_display(from_json(
             R"({"process_count":4,"logical_cores_used":3.9})")) == "4 MPI ranks (3.9 cores)",
         "fractional logical cores remain visible");
  return failures ? 1 : 0;
}
