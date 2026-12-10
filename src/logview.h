#ifndef LOGVIEW_H
#define LOGVIEW_H

#include <QtGui/qcolor.h>
#include <QtWidgets/qplaintextedit.h>

class LogView : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit LogView(QWidget* parent = nullptr);

    void append(const QString& text, const QColor& color = {});
    void appendHeader(const QString& title);

private:
    bool m_following = true;
};

#endif // LOGVIEW_H
