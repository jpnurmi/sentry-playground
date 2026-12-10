#include "daemonlog.h"
#include "playground.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>

static constexpr int kPollInterval = 100;

DaemonLog::DaemonLog(QWidget* parent)
    : LogView(parent)
{
    setPlaceholderText("Not initialized");

    m_pollTimer.setInterval(kPollInterval);
    connect(&m_pollTimer, &QTimer::timeout, this, &DaemonLog::poll);

    Playground* playground = Playground::instance();
    connect(playground, &Playground::lastRunDaemonLog, this, [this](const QString& path, const QString& log) {
        appendHeader("last run: " + QDir::toNativeSeparators(path));
        append(log);
    });
    connect(playground, &Playground::initializedChanged, this, [this, playground]() {
        follow(playground->daemonLogPath());
    });
    follow(playground->daemonLogPath());
}

void DaemonLog::follow(const QString& path)
{
    m_path = path;
    m_offset = 0;
    m_decoder = QStringDecoder(QStringDecoder::Utf8);
    if (path.isEmpty()) {
        m_pollTimer.stop();
        return;
    }

    appendHeader(QDir::toNativeSeparators(path));
    m_pollTimer.start();
    poll();
}

void DaemonLog::poll()
{
    // reopen on every poll to not keep sentry from removing the run directory
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly) || file.size() <= m_offset || !file.seek(m_offset))
        return;
    const QByteArray data = file.readAll();
    m_offset += data.size();
    append(m_decoder(data));
}
