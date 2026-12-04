#pragma once

#include <QByteArray>
#include <QObject>
#include <QTimer>

#include <functional>

class QImage;
class QProcess;

class OfflineOcr final : public QObject
{
public:
    enum class Output { Text, CharacterBoxes, TableBoxes };
    enum class Error { None, Unavailable, InvalidImage, StartFailed, Failed, TimedOut };
    using Completion = std::function<void(const QByteArray &, Error)>;

    OfflineOcr();
    ~OfflineOcr() override;
    void recognize(const QImage &image, Output output, Completion completion);
    void cancel();
    static QString errorMessage(Error error);

private:
    void finish(const QByteArray &data, Error error);

    QTimer m_timeout;
    QProcess *m_process = nullptr;
    Completion m_completion;
};
