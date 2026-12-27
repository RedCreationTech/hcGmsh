#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeOdbReader.h"
#include "CaeActiveFrames.h"
#include "CaeProgress.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <numeric>
#include <vtkExodusIIReader.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkNew.h>

namespace gmp {
// The mesh may be unchanged while a preprocessing direction has changed.
// Check the bytes read by the bridge, including nested inputs, off the UI
// thread.
bool CaeOdbReader::inputsCurrent(CaeProgress &task) const {
  QFileInfo odb(params.value("odb").toString());
  if (!params.value("nodal_error").toString().isEmpty())
    return false;
  if (deckFiles.isEmpty())
    return !QFileInfo::exists(
        odb.dir().filePath(odb.completeBaseName() + ".inp"));
  auto root = odb.dir();
  for (auto it = deckFiles.cbegin(); it != deckFiles.cend(); ++it) {
    QFileInfo entry(root.filePath(it.key()));
    if (!entry.isFile() ||
        entry.canonicalFilePath() != entry.absoluteFilePath())
      return false;
    QFile file(entry.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly))
      return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!file.atEnd()) {
      if (task.stop)
        return false;
      auto bytes = file.read(256 * 1024);
      if (bytes.isEmpty())
        return false;
      hash.addData(bytes);
    }
    if (file.error() != QFileDevice::NoError ||
        hash.result().toHex() != it.value())
      return false;
  }
  return true;
}

void CaeOdbReader::open(const QString &path, CaeProgress &task) {
  auto program = qEnvironmentVariable("GMP_ABAQUS_COMMAND");
  if (program.isEmpty())
    program = QStandardPaths::findExecutable("abaqus");
#ifdef Q_OS_WIN
  if (program.isEmpty())
    program = QStandardPaths::findExecutable("abaqus.bat");
#endif
  if (!QFileInfo(program).isAbsolute() || !QFileInfo(program).isFile()) {
    task.error = "未找到 Abaqus。请将 GMP_ABAQUS_COMMAND 设为本机 Abaqus "
                 "启动程序的绝对路径。";
    return;
  }
  if (!directory.isValid() ||
      !QFile::copy(":/cae/read_odb.py", directory.filePath("read_odb.py"))) {
    task.error = "无法准备临时读取目录";
    return;
  }
  // User file names never enter the command line, including Windows .bat.
  QFile request(directory.filePath("request.json"));
  auto json =
      QJsonDocument(QJsonObject{{"path", QFileInfo(path).absoluteFilePath()}})
          .toJson();
  if (!request.open(QIODevice::WriteOnly) ||
      request.write(json) != json.size() || !request.flush()) {
    task.error = "无法写入临时请求";
    return;
  }
  request.close();
  QProcess process;
  process.setWorkingDirectory(directory.path());
  process.setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_WIN
  auto ext = QFileInfo(program).suffix().toLower();
  if (ext == "bat" || ext == "cmd") {
    if (program.contains('"') || program.contains('%') ||
        program.contains('\n') || program.contains('\r')) {
      task.error = "请检查 Abaqus 启动程序路径";
      return;
    }
    process.setNativeArguments(
        QString("/d /v:off /s /c \"\"%1\" python read_odb.py\"")
            .arg(QDir::toNativeSeparators(program)));
    process.start(qEnvironmentVariable("ComSpec", "cmd.exe"), QStringList{});
  } else
#endif
    process.start(program, {"python", "read_odb.py"});
  if (!process.waitForStarted(10000)) {
    task.error = "启动 Abaqus Python 失败 · " + process.errorString();
    return;
  }
  process.closeWriteChannel();
  QByteArray log;
  while (!process.waitForFinished(100) &&
         process.state() != QProcess::NotRunning) {
    log = (log + process.readAll()).right(4096);
    if (task.stop) {
      QFile flag(directory.filePath("cancel"));
      if (flag.open(QIODevice::WriteOnly))
        flag.close();
      if (!process.waitForFinished(2500)) {
        process.kill();
        process.waitForFinished();
      }
      return;
    }
  }
  log = (log + process.readAll()).right(4096);
  if (task.stop)
    return;
  auto read = [&](QString file) {
    QFile f(directory.filePath(file));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{};
  };
  const auto report = QJsonDocument::fromJson(read("report.json")).object();
  if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 ||
      report.isEmpty()) {
    QString reason = QString::fromUtf8(read("error.txt")).trimmed();
    if (reason.isEmpty())
      reason = QString::fromLocal8Bit(log).trimmed().right(360);
    task.error =
        reason.isEmpty() ? "未收到结果，请检查 Abaqus 许可和版本。" : reason;
    return;
  }
  const auto files = report["deck_files"].toObject();
  for (auto it = files.constBegin(); it != files.constEnd(); ++it)
    deckFiles.insert(it.key(), it.value().toString().toLatin1());
  auto frames = report["frames"].toInt();
  auto steps =
      QJsonDocument(report["steps"].toArray()).toJson(QJsonDocument::Compact);
  QString output = directory.filePath("fields.e");
  vtkNew<vtkExodusIIReader> reader;
  reader->ApplyDisplacementsOff();
  reader->SetFileName(output.toUtf8().constData());
  reader->UpdateInformation();
  if (frames < 1 || reader->GetNumberOfTimeSteps() != frames ||
      reader->GetErrorCode()) {
    task.error = "无法核对输出数据库的帧数";
    return;
  }
  std::vector<double> keys(frames);
  std::iota(keys.begin(), keys.end(), 0.);
  history::ActiveFrames decoded(steps, keys);
  std::vector<int> ids;
  std::vector<double> axis;
  if (!decoded.annotated || !decoded.project(ids, axis) ||
      int(ids.size()) != frames) {
    task.error = "不支持此分析步坐标或存在无效帧";
    return;
  }
  reader->SetAllArrayStatus(vtkExodusIIReader::NODAL, 1);
  reader->SetAllArrayStatus(vtkExodusIIReader::ELEM_BLOCK, 1);
  reader->Update();
  if (reader->GetErrorCode() || !reader->GetOutput() ||
      !reader->GetOutput()->GetNumberOfPoints()) {
    task.error = "无法读取输出数据库几何";
    return;
  }
  elements = report["elements"].toObject();
  const auto systems = report["systems"].toObject();
  for (auto it = systems.constBegin(); it != systems.constEnd(); ++it) {
    const auto datum = it.value().toObject();
    const auto origin = datum["origin"].toArray(),
               axes = datum["axes"].toArray();
    SessionFrame frame;
    if (datum["type"] == "CYLINDRICAL")
      frame.system = tensor::System::Cylindrical;
    if (datum["type"] == "SPHERICAL")
      frame.system = tensor::System::Spherical;
    for (int j = 0; j < 3; ++j) {
      const auto row = axes.at(j).toArray();
      if (origin.size() != 3 || axes.size() != 3 || row.size() != 3) {
        task.error = "坐标系数据不完整 · " + it.key();
        return;
      }
      frame.reference.origin[j] = origin.at(j).toDouble();
      for (int k = 0; k < 3; ++k)
        frame.reference.basis[j][k] = row.at(k).toDouble();
    }
    datums.insert(it.key(), frame);
  }
  params = {
      {"odb", path},
      {"exodus", output},
      {"step_times", steps},
      {"archived", true},
      {"status", "Completed"},
      {"nodal_files", deckFiles.keys()},
      {"nodal_count", report["nodal_count"].toInt()},
      {"nodal_error", report["nodal_error"].toString()},
      {"element_vectors", report["element_vectors"].toVariant().toStringList()},
      {"nodal_vectors", report["nodal_vectors"].toVariant().toStringList()},
      {"angular_fields", report["angular_fields"].toVariant().toStringList()},
      {"tensor_fields", report["tensor_fields"].toVariant().toStringList()},
      {"block_instances", report["block_instances"].toVariant().toStringList()},
      {"instances", report["instances"].toVariant().toStringList()},
      {"fields", report["fields"].toVariant().toStringList()},
      {"skipped", report["skipped"].toVariant().toStringList()}};
}
} // namespace gmp
#endif
