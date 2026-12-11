#include "logview.h"
#include "style.h"

#include <QtGui/qfontdatabase.h>
#include <QtGui/qtextcursor.h>
#include <QtWidgets/qscrollbar.h>

LogView::LogView(QWidget* parent)
    : QPlainTextEdit(parent)
{
    setReadOnly(true);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setMaximumBlockCount(5000);
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSizeF(font.pointSizeF() - 1);
    setFont(font);
    const QColor textColor = palette().color(QPalette::WindowText);
    setStyleSheet(QStringLiteral(
        "QPlainTextEdit {"
        " background: %1;"
        " border: none;"
        " padding: 6px;"
        " }")
            .arg(Style::cssRgb(Style::blendedColor(palette().color(QPalette::Window), textColor, 10))));

    // keep following the output until scrolled away from the end
    QScrollBar* scrollBar = verticalScrollBar();
    connect(scrollBar, &QAbstractSlider::rangeChanged, this, [this, scrollBar]() {
        if (m_following)
            scrollBar->setValue(scrollBar->maximum());
    });
    connect(scrollBar, &QAbstractSlider::valueChanged, this, [this, scrollBar](int value) {
        m_following = value == scrollBar->maximum();
    });
}

void LogView::append(const QString& text, const QColor& color)
{
    QTextCharFormat format;
    if (color.isValid())
        format.setForeground(color);
    QTextCursor cursor(document());
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(text, format);
}

void LogView::appendHeader(const QString& title)
{
    // a header like tail's between files
    const QString header = QStringLiteral("==> %1 <==\n").arg(title);
    append(document()->isEmpty() ? header : '\n' + header, palette().color(QPalette::PlaceholderText));
}
