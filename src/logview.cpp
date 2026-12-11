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
    // a dark terminal in a dark theme, and a tinted pane in a light theme
    const QColor windowColor = palette().color(QPalette::Window);
    const QColor textColor = palette().color(QPalette::WindowText);
    const bool dark = windowColor.lightness() < textColor.lightness();
    setStyleSheet(QStringLiteral(
        "QPlainTextEdit {"
        " background: %1;"
        " color: %2;"
        " border: none;"
        " padding: 6px;"
        " selection-background-color: #3b82f6;"
        " }")
            .arg(dark ? QStringLiteral("#111318") : Style::cssRgb(Style::blendedColor(windowColor, textColor, 10)),
                dark ? QStringLiteral("#e6edf3") : Style::cssRgb(textColor)));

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
