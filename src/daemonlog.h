#ifndef DAEMONLOG_H
#define DAEMONLOG_H

#include <QtCore/qstringconverter.h>
#include <QtCore/qtimer.h>
#include <QtGui/qcolor.h>
#include <QtWidgets/qplaintextedit.h>

class DaemonLog : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit DaemonLog(QWidget* parent = nullptr);

private:
    void follow(const QString& path);
    void appendHeader(const QString& title);
    void poll();
    void append(const QString& text, const QColor& color = {});

    QTimer m_pollTimer;
    QString m_path;
    qint64 m_offset = 0;
    QStringDecoder m_decoder;
    bool m_following = true;
};

#endif // DAEMONLOG_H
