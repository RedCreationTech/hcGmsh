#pragma once

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVariantMap>
#include <QtEndian>

namespace gmp {

// MOOSE stores mesh splits and one restart directory per rank. A complete
// older step does not make a partial newest step safe to recover implicitly.
struct JobCheckpoint {
  QString base; // workdir-relative file base for --recover
  QString problem;
  QStringList files;
  bool legacy = false;
  int meshParts = 0;

  bool valid() const { return !base.isEmpty() && problem.isEmpty(); }
  QString description() const {
    if (!valid())
      return problem;
    if (legacy)
      return base + " · 单文件检查点";
    return QString("%1 · %2 个文件 · 原步号 %3 · 网格分片 %4")
        .arg(base)
        .arg(files.size())
        .arg(QFileInfo(base).fileName().toULongLong())
        .arg(meshParts);
  }

  QString fingerprint() const {
    if (!valid())
      return {};
    QCryptographicHash digest(QCryptographicHash::Sha256);
    for (const auto &path : files) {
      QFile file(path);
      QCryptographicHash content(QCryptographicHash::Sha256);
      if (!file.open(QIODevice::ReadOnly) || !content.addData(&file) ||
          file.error() != QFileDevice::NoError || file.pos() != file.size())
        return {};
      digest.addData(content.result());
    }
    return base + "/" + QString::fromLatin1(digest.result().toHex());
  }

  static JobCheckpoint inspect(const QVariantMap &job) {
    const QFileInfo input(job.value("input").toString());
    JobCheckpoint cp;
    auto fail = [&](const QString &reason) {
      cp.problem = reason;
      return cp;
    };
    if (!input.isFile() || job.value("queue").toBool())
      return fail("需要已中断的本地作业、原提交设置与检查点");
    const auto root = input.absoluteDir();
    static const QRegularExpression pattern(
        R"(^(\d+)(-restart-\d+\.rd|-mesh\.cpa\.gz|\.rd)$)");
    QString folder, step;
    for (const auto &name :
         root.entryList({"*_cp"}, QDir::Dirs | QDir::NoSymLinks)) {
      QDir dir(root.filePath(name));
      for (const auto &entry : dir.entryList(
               QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System)) {
        const auto match = pattern.match(entry);
        if (!match.hasMatch())
          continue;
        if (!folder.isEmpty() && folder != name)
          return fail("发现多组检查点，请核对作业目录");
        folder = name;
        const auto value = match.captured(1);
        bool ok;
        const auto number = value.toULongLong(&ok);
        if (!ok ||
            (!step.isEmpty() && number == step.toULongLong() && value != step))
          return fail("检查点步号有歧义");
        if (step.isEmpty() || number > step.toULongLong()) {
          step = value;
          cp.legacy = match.captured(2) == ".rd";
        } else if (value == step && cp.legacy != (match.captured(2) == ".rd"))
          return fail("同一步存在两种检查点格式");
      }
    }
    if (step.isEmpty())
      return fail("未找到可识别的本地检查点");
    cp.base = folder + "/" + step;
    const auto prefix = root.filePath(cp.base);
    auto add = [&](const QString &path, QByteArray magic = {},
                   bool allowEmpty = false) {
      QFileInfo info(path);
      if (info.isSymLink() || !info.isFile() || !info.isReadable() ||
          (!allowEmpty && info.size() <= 0))
        return false;
      if (!magic.isEmpty()) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly) || f.read(magic.size()) != magic)
          return false;
      }
      cp.files << path;
      return true;
    };
    if (cp.legacy) {
      if (!add(prefix + ".rd"))
        return fail("单文件检查点缺失或为空 · " + cp.base);
      return cp;
    }
    auto directory = [](const QString &path) {
      QFileInfo f(path);
      return !f.isSymLink() && f.isDir() && f.isReadable();
    };
    auto state = [&](const QString &dir, bool metadata) {
      return directory(dir) && add(dir + "/header", "RD") &&
             add(dir + "/data", {}, metadata);
    };
    auto settings =
        QJsonDocument::fromJson(job.value("submitted_settings").toByteArray())
            .object();
    const int ranks = settings.value("use_mpi").toBool()
                          ? settings.value("mpi_ranks").toInt()
                          : 1;
    if (ranks < 1 || ranks > 1024)
      return fail("检查点的原进程数无效");
    for (int rank = 0; rank < ranks; ++rank) {
      const auto name = QString("-restart-%1.rd").arg(rank);
      if (!state(prefix + name, false))
        return fail("状态文件缺失或损坏 · " + cp.base + name);
      // MOOSE RestartableDataWriter v4 on little-endian 64-bit builds
      // stores n_procs after RD, uint32 version and size_t type hash.
      QFile header(prefix + name + "/header");
      if (!header.open(QIODevice::ReadOnly))
        return fail("状态头不可读 · " + cp.base + name);
      const auto bytes = header.read(18);
      if (bytes.size() < 6)
        return fail("状态头截断 · " + cp.base + name);
      if (qFromLittleEndian<quint32>(bytes.constData() + 2) == 4) {
        if (bytes.size() < 18)
          return fail("状态头截断 · " + cp.base + name);
        const auto procs = qFromLittleEndian<quint32>(bytes.constData() + 14);
        if (procs != quint32(ranks))
          return fail(QString("状态头进程数 %1 与原提交 %2 不符 · %3")
                          .arg(procs)
                          .arg(ranks)
                          .arg(cp.base + name));
      }
    }
    if (QDir(root.filePath(folder))
            .entryList({step + "-restart-*.rd"},
                       QDir::AllEntries | QDir::System)
            .size() != ranks)
      return fail("多余的进程状态 · " + cp.base);
    const auto mesh = prefix + "-mesh.cpa.gz";
    if (!directory(mesh) || !state(mesh + "/meta_data_mesh.rd", true))
      return fail("网格元数据缺失或损坏 · " + cp.base);
    // A replicated mesh has only one split even for parallel jobs.
    const int parts = QDir(mesh).exists(QString::number(ranks)) ? ranks : 1;
    cp.meshParts = parts;
    for (const auto &entry :
         QDir(mesh).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      bool numeric;
      entry.toUInt(&numeric);
      if (numeric && entry != QString::number(parts))
        return fail("网格分片目录与原提交不符 · " + cp.base);
    }
    const auto splits = mesh + "/" + QString::number(parts);
    const auto gzip = QByteArray::fromHex("1f8b");
    if (!directory(splits) || !add(splits + "/header.gz", gzip))
      return fail("网格头缺失或损坏 · " + cp.base);
    for (int rank = 0; rank < parts; ++rank) {
      auto name = QString("/split-%1-%2.gz").arg(parts).arg(rank);
      if (!add(splits + name, gzip))
        return fail("网格分片缺失或损坏 · " + cp.base + name);
    }
    if (QDir(splits)
            .entryList({"split-*.gz"}, QDir::AllEntries | QDir::System)
            .size() != parts)
      return fail("多余的网格分片 · " + cp.base);
    return cp;
  }
};
} // namespace gmp
