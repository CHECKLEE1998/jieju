#include "offline_ocr.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QStandardPaths>

#include <utility>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

OfflineOcr::OfflineOcr()
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] { finish({}, Error::TimedOut); });
}

OfflineOcr::~OfflineOcr()
{
    cancel();
    for (auto *process : findChildren<QProcess *>()) {
        if (process->state() != QProcess::NotRunning) {
            process->waitForFinished(1000);
        }
    }
}

void OfflineOcr::recognize(const QImage &image, Output output, Completion completion)
{
    cancel();
    m_completion = std::move(completion);
    const QDir bundle(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("ocr")));
#ifdef Q_OS_WIN
    const QString bundled = bundle.filePath(QStringLiteral("tesseract.exe"));
#else
    const QString bundled = bundle.filePath(QStringLiteral("tesseract"));
#endif
    const bool hasBundledEngine = QFileInfo(bundled).isExecutable();
    const QString engine = hasBundledEngine ? bundled : QStandardPaths::findExecutable(QStringLiteral("tesseract"));
    if (engine.isEmpty()) {
        finish({}, Error::Unavailable);
        return;
    }

    QByteArray input;
    QBuffer buffer(&input);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG", 100)) {
        finish({}, Error::InvalidImage);
        return;
    }
    buffer.close();

    QStringList arguments{QStringLiteral("stdin"), QStringLiteral("stdout"),
                          QStringLiteral("-l"), QStringLiteral("chi_sim+eng"),
                          QStringLiteral("--psm"),
                          output == Output::TableBoxes ? QStringLiteral("6") : QStringLiteral("11")};
    auto *process = new QProcess(this);
    m_process = process;
    if (hasBundledEngine) {
        // 避免 Windows 上的识别引擎解析包含中文的绝对路径。
        process->setWorkingDirectory(bundle.absolutePath());
        arguments << QStringLiteral("--tessdata-dir") << QStringLiteral("tessdata");
    }
    if (output != Output::Text) {
        arguments << QStringLiteral("-c") << QStringLiteral("tessedit_create_hocr=1")
                  << QStringLiteral("-c") << QStringLiteral("hocr_char_boxes=1");
    }
#ifdef Q_OS_WIN
    process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
        arguments->flags |= CREATE_NO_WINDOW;
    });
#endif
    connect(process, &QProcess::started, this, [process, input = std::move(input)]() mutable {
        process->write(input);
        input.clear();
        process->closeWriteChannel();
    });
    connect(process, &QProcess::finished, this, [this, process](int exitCode, QProcess::ExitStatus status) {
        if (exitCode != 0 || status != QProcess::NormalExit) {
            finish({}, Error::Failed);
        } else {
            finish(process->readAllStandardOutput(), Error::None);
        }
    });
    connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finish({}, Error::StartFailed);
        }
    });
    m_timeout.start(30000);
    process->start(engine, arguments);
}

void OfflineOcr::cancel()
{
    m_timeout.stop();
    m_completion = {};
    if (auto *process = std::exchange(m_process, nullptr)) {
        disconnect(process, nullptr, this, nullptr);
        if (process->state() == QProcess::NotRunning) {
            process->deleteLater();
            return;
        }
        connect(process, &QProcess::stateChanged, process, [process](QProcess::ProcessState state) {
            if (state == QProcess::NotRunning) {
                process->deleteLater();
            }
        });
        process->kill();
    }
}

void OfflineOcr::finish(const QByteArray &data, Error error)
{
    auto completion = std::move(m_completion);
    cancel();
    if (completion) {
        completion(data, error);
    }
}

QString OfflineOcr::errorMessage(Error error)
{
    switch (error) {
    case Error::Unavailable:
        return QCoreApplication::translate("TextRecognitionPanel", "找不到文字识别组件。请使用包含 OCR 组件的发布包。");
    case Error::InvalidImage:
        return QCoreApplication::translate("TextRecognitionPanel", "无法读取待识别的图片。");
    case Error::StartFailed:
        return QCoreApplication::translate("TextRecognitionPanel", "无法启动文字识别组件。");
    case Error::Failed:
        return QCoreApplication::translate("TextRecognitionPanel", "文字识别失败。请检查简体中文和英文识别组件。");
    case Error::TimedOut:
        return QCoreApplication::translate("TextRecognitionPanel", "识别超时，请重试。");
    case Error::None:
        return {};
    }
    return {};
}
