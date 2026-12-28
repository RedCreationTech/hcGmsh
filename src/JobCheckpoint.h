#pragma once

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QVariantMap>
#include <vtk_zlib.h>

namespace gmp {

// MOOSE stores mesh splits and one restart directory per rank. A complete
// older step does not make a partial newest step safe to recover implicitly.
struct JobCheckpoint {
  QString base; // workdir-relative file base for --recover
  QString problem;
  QStringList files;
  bool legacy = false;
  int meshParts = 0;
  QString interrupted, interruptionReason;
  QStringList interruptedFiles;

  bool valid() const { return !base.isEmpty() && problem.isEmpty(); }
  QString description() const {
    if (!valid())
      return problem;
    if (legacy)
      return base + " · 单文件检查点";
    const auto warning =
        interrupted.isEmpty()
            ? QString()
            : interrupted + " 写入不完整，将重算该步。\n恢复自 ";
    return warning + QString("%1 · %2 个文件 · 原步号 %3 · 网格分片 %4")
                         .arg(base)
                         .arg(files.size())
                         .arg(QFileInfo(base).fileName().toULongLong())
                         .arg(meshParts);
  }

  QString fingerprint() const {
    if (!valid())
      return {};
    QCryptographicHash digest(QCryptographicHash::Sha256);
    for (const auto &path : files + interruptedFiles) {
      QFile file(path);
      QCryptographicHash content(QCryptographicHash::Sha256);
      if (!file.open(QIODevice::ReadOnly) || !content.addData(&file) ||
          file.error() != QFileDevice::NoError || file.pos() != file.size())
        return {};
      digest.addData(content.result());
    }
    return base + "/" + QString::fromLatin1(digest.result().toHex());
  }

  // A prior step is only proposed for a torn write observed at job exit.
  // Never reinterpret later edits or missing files as a reason to roll back.
  static JobCheckpoint inspect(const QVariantMap &job, bool atExit = false) {
    auto latest = scan(job);
    const auto recorded = job.value("incomplete_checkpoint").toString();
    if (!atExit && !recorded.isEmpty() &&
        (latest.base != recorded || !latest.torn)) {
      latest.problem = "中断时的检查点已变化，请核对原目录";
      return latest;
    }
    if (!latest.torn || (!atExit && recorded.isEmpty()))
      return latest;
    auto prior = scan(job, latest.base);
    if (!prior.valid() || prior.legacy) {
      latest.problem += " · 上一检查点不可用 · " + prior.problem;
      return latest;
    }
    prior.interrupted = latest.base;
    prior.interruptionReason = latest.problem;
    prior.interruptedFiles = latest.files;
    return prior;
  }

private:
  bool torn = false;

  // RestartableDataWriter v4, little-endian 64-bit layout. Read only
  // lengths and record boundaries. Never allocate from lengths on disk.
  static QString validateState(const QString &dir, int ranks,
                               bool &shortWrite) {
    QFile file(dir + "/header");
    if (!file.open(QIODevice::ReadOnly))
      return "状态头不可读";
    QDataStream in(&file);
    in.setByteOrder(QDataStream::LittleEndian);
    auto truncated = [&]() -> QString {
      shortWrite = file.error() == QFileDevice::NoError;
      return "状态头截断";
    };
    quint32 version, procs;
    quint64 hash, threads;
    if (file.read(2) != "RD")
      return "状态头损坏";
    in >> version;
    if (in.status() != QDataStream::Ok)
      return "状态头损坏";
    // Other formats are left to the matching solver.
    if (version != 4)
      return {};
    in >> hash >> procs >> threads;
    if (in.status() != QDataStream::Ok)
      return truncated();
    if (procs != quint32(ranks))
      return QString("状态头进程数 %1 与原提交 %2 不符").arg(procs).arg(ranks);
    if (!threads || threads > quint64(file.bytesAvailable()) / 8)
      return truncated();
    quint64 entries = 0;
    for (quint64 t = 0; t < threads; ++t) {
      quint64 count;
      in >> count;
      if (in.status() != QDataStream::Ok || count > quint64(file.size()) ||
          entries > quint64(file.size()) - count)
        return truncated();
      entries += count;
    }
    auto skipString = [&] {
      quint32 length;
      in >> length;
      return in.status() == QDataStream::Ok && length &&
             length <= quint64(file.bytesAvailable()) &&
             file.seek(file.pos() + length);
    };
    quint64 remaining = QFileInfo(dir + "/data").size();
    for (quint64 i = 0; i < entries; ++i) {
      quint64 size;
      quint8 context;
      if (!skipString())
        return truncated();
      in >> size >> hash;
      if (!skipString())
        return truncated();
      in >> context;
      if (in.status() != QDataStream::Ok)
        return truncated();
      if (context > 1)
        return "状态头标记损坏";
      if (size > remaining) {
        shortWrite = true;
        return "状态数据截断";
      }
      remaining -= size;
    }
    if (remaining || !file.atEnd())
      return "状态文件长度不符";
    return {};
  }

  // Stream the complete gzip member, including the CRC and ISIZE trailer.
  // EOF before Z_STREAM_END is distinct from a corrupt stream or read error.
  static QString validateMesh(const QString &path, bool &shortWrite) {
    QFile file(path);
    z_stream stream{};
    if (!file.open(QIODevice::ReadOnly) ||
        inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK)
      return "压缩流不可读";
    auto end = qScopeGuard([&] { inflateEnd(&stream); });
    unsigned char input[32768], output[32768];
    bool produced = false;
    for (;;) {
      if (!stream.avail_in) {
        auto count = file.read(reinterpret_cast<char *>(input), sizeof input);
        if (count < 0)
          return "压缩流读取失败";
        stream.next_in = input;
        stream.avail_in = static_cast<uInt>(count);
      }
      stream.next_out = output;
      stream.avail_out = sizeof output;
      const auto result = inflate(&stream, Z_NO_FLUSH);
      produced |= stream.avail_out != sizeof output;
      if (result == Z_STREAM_END) {
        if (!produced || stream.avail_in || !file.atEnd())
          return "压缩流长度异常";
        return {};
      }
      if (result == Z_BUF_ERROR && !stream.avail_in && file.atEnd()) {
        shortWrite = produced;
        return "压缩流截断";
      }
      if (result != Z_OK)
        return "压缩流校验失败";
    }
  }

  static JobCheckpoint scan(const QVariantMap &job,
                            const QString &before = {}) {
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
        if (!before.isEmpty() &&
            number >= QFileInfo(before).fileName().toULongLong())
          continue;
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
    const auto mesh = prefix + "-mesh.cpa.gz";
    if (!directory(mesh))
      return fail("网格目录缺失或损坏 · " + cp.base);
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
    // libMesh writes the mesh before MOOSE's metadata. Other ranks may
    // already have partial state files when a split write is interrupted.
    const auto meshFiles = cp.files;
    cp.files.clear();
    QString tornMesh;
    for (const auto &file : meshFiles) {
      bool shortWrite = false;
      const auto error = validateMesh(file, shortWrite);
      if (error.isEmpty())
        continue;
      const auto issue = "网格" + error + " · " + root.relativeFilePath(file);
      if (!shortWrite)
        return fail(issue);
      tornMesh = issue;
    }
    if (!tornMesh.isEmpty()) {
      // Fingerprint every existing fragment, even empty rank headers.
      auto remember = [&](const QString &dir) {
        if (QFileInfo(dir).isSymLink())
          return false;
        if (!QFileInfo::exists(dir))
          return true;
        if (!directory(dir))
          return false;
        for (const auto &entry :
             QDir(dir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot |
                                 QDir::System | QDir::Hidden))
          if ((entry != "header" && entry != "data") ||
              !add(dir + "/" + entry, {}, true))
            return false;
        return true;
      };
      for (int rank = 0; rank < ranks; ++rank)
        if (!remember(prefix + QString("-restart-%1.rd").arg(rank)))
          return fail("中断的状态目录异常 · " + cp.base);
      if (!remember(mesh + "/meta_data_mesh.rd"))
        return fail("中断的网格元数据异常 · " + cp.base);
      cp.files << meshFiles;
      cp.torn = true;
      return fail(tornMesh);
    }
    for (int rank = 0; rank < ranks; ++rank) {
      const auto name = QString("-restart-%1.rd").arg(rank);
      if (!state(prefix + name, false))
        return fail("状态文件缺失或损坏 · " + cp.base + name);
    }
    if (QDir(root.filePath(folder))
            .entryList({step + "-restart-*.rd"},
                       QDir::AllEntries | QDir::System)
            .size() != ranks)
      return fail("多余的进程状态 · " + cp.base);
    if (!state(mesh + "/meta_data_mesh.rd", true))
      return fail("网格元数据缺失或损坏 · " + cp.base);
    cp.files << meshFiles;
    for (int rank = 0; rank <= ranks; ++rank) {
      const auto stateDir = rank == ranks
                                ? mesh + "/meta_data_mesh.rd"
                                : prefix + QString("-restart-%1.rd").arg(rank);
      const auto issue = validateState(stateDir, ranks, cp.torn);
      if (!issue.isEmpty())
        return fail(issue + " · " + root.relativeFilePath(stateDir));
    }
    return cp;
  }
};
} // namespace gmp
