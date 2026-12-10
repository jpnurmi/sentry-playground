#ifndef DAEMONLOG_H
#define DAEMONLOG_H

#include "logview.h"

#include <QtCore/qstringconverter.h>
#include <QtCore/qtimer.h>

class DaemonLog : public LogView
{
    Q_OBJECT

public:
    explicit DaemonLog(QWidget* parent = nullptr);

private:
    void follow(const QString& path);
    void poll();

    QTimer m_pollTimer;
    QString m_path;
    qint64 m_offset = 0;
    QStringDecoder m_decoder;
};

#endif // DAEMONLOG_H
