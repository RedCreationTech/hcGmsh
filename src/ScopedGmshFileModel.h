#pragma once
#include <QString>
#include <algorithm>
#include <gmsh.h>
#include <string>
#include <vector>

namespace gmp {
// VtkViewer 与建模/网格面板共享同一个进程内 Gmsh 会话。把预览文件合并
// 到独立临时模型，读取后只删除该模型，避免 open/remove 破坏业务模型。
class ScopedGmshFileModel {
 public:
  explicit ScopedGmshFileModel(const QString& path) {
    if (!gmsh::isInitialized()) {
      gmsh::initialize(0, nullptr, false, false);
    }
    gmsh::option::setNumber("General.Terminal", 0);

    std::vector<std::string> names;
    gmsh::model::list(names);
    gmsh::model::getCurrent(previous_model_);
    has_previous_model_ =
        std::find(names.begin(), names.end(), previous_model_) != names.end();
    do {
      temporary_model_ = "gmp_vtk_preview_" +
                         std::to_string(++next_temporary_model_id_);
    } while (std::find(names.begin(), names.end(), temporary_model_) !=
             names.end());
    try {
      gmsh::model::add(temporary_model_);
      gmsh::merge(path.toStdString());
    } catch (...) {
      restore();
      throw;
    }
  }

  ScopedGmshFileModel(const ScopedGmshFileModel&) = delete;
  ScopedGmshFileModel& operator=(const ScopedGmshFileModel&) = delete;

  ~ScopedGmshFileModel() { restore(); }

 private:
  void restore() noexcept {
    if (!temporary_model_.empty()) {
      try {
        gmsh::model::setCurrent(temporary_model_);
        gmsh::model::remove();
      } catch (...) {
      }
      temporary_model_.clear();
    }
    if (has_previous_model_) {
      try {
        std::vector<std::string> names;
        gmsh::model::list(names);
        if (std::find(names.begin(), names.end(), previous_model_) !=
            names.end()) {
          gmsh::model::setCurrent(previous_model_);
        }
      } catch (...) {
      }
    }
  }

  inline static unsigned long long next_temporary_model_id_ = 0;
  std::string previous_model_;
  std::string temporary_model_;
  bool has_previous_model_ = false;
};

} // namespace gmp
