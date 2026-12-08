#include "daemonlog.h"
#include "playground.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qtextcursor.h>
#include <QtWidgets/qscrollbar.h>

static constexpr int kPollInterval = 100;

DaemonLog::DaemonLog(QWidget* parent)
    : QPlainTextEdit(parent)
{
    setReadOnly(true);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setMaximumBlockCount(5000);
    setPlaceholderText("Not initialized");
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSizeF(font.pointSizeF() - 1);
    setFont(font);
    setStyleSheet(
        "QPlainTextEdit {"
        " background: #111318;"
        " color: #e6edf3;"
        " border: none;"
        " padding: 6px;"
        " selection-background-color: #3b82f6;"
        " }");

    // keep following the output until scrolled away from the end
    QScrollBar* scrollBar = verticalScrollBar();
    connect(scrollBar, &QAbstractSlider::rangeChanged, this, [this, scrollBar]() {
        if (m_following)
            scrollBar->setValue(scrollBar->maximum());
    });
    connect(scrollBar, &QAbstractSlider::valueChanged, this, [this, scrollBar](int value) {
        m_following = value == scrollBar->maximum();
    });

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

void DaemonLog::appendHeader(const QString& title)
{
    // a header like tail's between files
    const QString header = QStringLiteral("==> %1 <==\n").arg(title);
    append(document()->isEmpty() ? header : '\n' + header, QColor("#8b949e"));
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

void DaemonLog::append(const QString& text, const QColor& color)
{
    QTextCharFormat format;
    if (color.isValid())
        format.setForeground(color);
    QTextCursor cursor(document());
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(text, format);
}
