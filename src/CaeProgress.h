#pragma once
#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <atomic>
#include <memory>

namespace gmp {
// A task owns its unpublished output until the worker has stopped. Keep the
// event loop responsive, including while an external library unwinds on cancel.
struct CaeProgress {
  std::atomic_bool stop{false};
  std::atomic_int percent{0};
  QString error;
  class Window : public QDialog {
  public:
    using QDialog::QDialog;
    QPushButton *cancel = nullptr;
    void reject() override {
      if (cancel)
        cancel->click();
    }
  };
  template <class Work>
  bool run(QWidget *owner, QString title, QString object, Work work,
           bool cancellable = true) {
    Window dlg(owner);
    dlg.setWindowTitle(title);
    dlg.setObjectName("caeProgress");
    dlg.setWindowModality(Qt::ApplicationModal);
    dlg.setMinimumWidth(420);
    auto l = new QVBoxLayout(&dlg);
    auto caption = new QLabel;
    caption->setTextFormat(Qt::PlainText);
    l->addWidget(caption);
    auto bar = new QProgressBar;
    l->addWidget(bar);
    auto cancel = new QPushButton("取消");
    cancel->setObjectName("caeCancelTask");
    dlg.cancel = cancel;
    cancel->setVisible(cancellable);
    cancel->setEnabled(cancellable);
    l->addWidget(cancel, 0, Qt::AlignRight);
    QObject::connect(cancel, &QPushButton::clicked, &dlg, [&] {
      stop = true;
      cancel->setEnabled(false);
      caption->setText("正在取消 · 等待后台操作退出");
    });
    QElapsedTimer clock;
    clock.start();
    QTimer tick;
    auto update = [&] {
      int n = percent.load();
      bar->setRange(0, n ? 100 : 0);
      if (n)
        bar->setValue(n);
      if (!stop)
        caption->setText(QString("%1 · %2    %3 ms")
                             .arg(title, object)
                             .arg(clock.elapsed()));
    };
    QObject::connect(&tick, &QTimer::timeout, &dlg, update);
    update();
    tick.start(32);
    std::unique_ptr<QThread> thread(QThread::create([&] {
      try {
        work();
      } catch (const std::exception &e) {
        error = QString::fromUtf8(e.what());
      } catch (...) {
        error = "解析失败，请检查文件或重建参数";
      }
    }));
    QObject::connect(thread.get(), &QThread::finished, &dlg, &QDialog::accept,
                     Qt::QueuedConnection);
    thread->start();
    dlg.exec();
    thread->wait();
    qInfo().noquote() << "CAE task" << title << object << clock.elapsed()
                      << "ms"
                      << (stop              ? "cancelled"
                          : error.isEmpty() ? "ok"
                                            : "failed");
    return !stop && error.isEmpty();
  }
};
} // namespace gmp
