#pragma once

#include <QDialog>

class ReleaseNotesDialog final : public QDialog
{
    Q_OBJECT

public:
    ReleaseNotesDialog(const QString &version, const QString &notes, QWidget *parent);

protected:
    void paintEvent(QPaintEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    bool m_acrylic;
};
