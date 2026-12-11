#include "style.h"

#include <QtCore/qmath.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpixmap.h>
#include <QtWidgets/qabstractspinbox.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qstyleoption.h>

static bool isComboBoxEditor(const QWidget* widget)
{
    for (QObject* parent = widget->parent(); parent; parent = parent->parent()) {
        if (qobject_cast<QComboBox*>(parent))
            return true;
        if (qobject_cast<QAbstractSpinBox*>(parent))
            return false;
    }
    return false;
}

static bool isEmbeddedEditor(const QWidget* widget)
{
    for (QObject* parent = widget->parent(); parent; parent = parent->parent()) {
        if (qobject_cast<QComboBox*>(parent) || qobject_cast<QAbstractSpinBox*>(parent))
            return true;
    }
    return false;
}

static bool isInputWidget(const QWidget* widget)
{
    if (qobject_cast<const QAbstractSpinBox*>(widget) || qobject_cast<const QComboBox*>(widget))
        return true;
    if (qobject_cast<const QLineEdit*>(widget))
        return !isEmbeddedEditor(widget);
    return false;
}

Style::Style(QStyle* style)
    : QProxyStyle(style)
{
}

QColor Style::blendedColor(QColor base, QColor overlay, int overlayAlpha)
{
    const qreal alpha = overlayAlpha / 255.0;
    return QColor(
        qRound(base.red() * (1 - alpha) + overlay.red() * alpha),
        qRound(base.green() * (1 - alpha) + overlay.green() * alpha),
        qRound(base.blue() * (1 - alpha) + overlay.blue() * alpha));
}

QString Style::cssRgb(const QColor& color)
{
    return QStringLiteral("rgb(%1, %2, %3)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue());
}

QString Style::cssRgba(QColor color, int alpha)
{
    color.setAlpha(alpha);
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

QString Style::cardStyle(const QPalette& palette, const QColor& color)
{
    const QColor window = palette.color(QPalette::Window);
    return QStringLiteral(
        "background: %1; border: 1px solid %2; border-radius: 6px;")
        .arg(cssRgb(blendedColor(window, color, 34)),
             cssRgb(blendedColor(window, color, 110)));
}

QString Style::circularButtonStyle(const QPalette& palette)
{
    const QColor window = palette.color(QPalette::Window);
    const QColor text = palette.color(QPalette::WindowText);
    return QStringLiteral(
        "QToolButton {"
        " border: none; border-radius: 11px;"
        " background: %1; padding: 0; }"
        "QToolButton:hover { background: %2; }"
        "QToolButton:pressed { background: %3; }")
        .arg(cssRgb(blendedColor(window, text, 34)),
             cssRgb(blendedColor(window, text, 52)),
             cssRgb(blendedColor(window, text, 68)));
}

QString Style::circularButtonStyle(const QPalette& palette, const QString& extra)
{
    const QColor window = palette.color(QPalette::Window);
    const QColor text = palette.color(QPalette::WindowText);
    return QStringLiteral(
        "QToolButton {"
        " border: none; border-radius: 11px;"
        " background: %1; padding: 0; %4 }"
        "QToolButton:hover { background: %2; }"
        "QToolButton:pressed { background: %3; }")
        .arg(cssRgb(blendedColor(window, text, 34)),
             cssRgb(blendedColor(window, text, 52)),
             cssRgb(blendedColor(window, text, 68)),
             extra);
}

QString Style::segmentedButtonStyle(const QPalette& palette, const QString& extra)
{
    const QColor window = palette.color(QPalette::Window);
    const QColor text = palette.color(QPalette::WindowText);
    return QStringLiteral(
        "QPushButton { color: %1; font-weight: bold; background: transparent;"
        " border: 1px solid %2; padding: 3px 12px; %3 }"
        "QPushButton:checked { background: %4; color: %5; }")
        .arg(cssRgb(blendedColor(window, text, 120)),
             cssRgb(blendedColor(window, text, 70)),
             extra,
             cssRgb(blendedColor(window, text, 44)),
             cssRgb(text));
}

QIcon Style::makeArrowIcon(const QPalette& palette, qreal dpr)
{
    const int size = 16;
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(palette.color(QPalette::Text), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.translate(size / 2.0, size / 2.0);
    p.drawLine(QPointF(-5, 0), QPointF(5, 0));
    p.drawLine(QPointF(5, 0), QPointF(1, -4));
    p.drawLine(QPointF(5, 0), QPointF(1, 4));
    return QIcon(pixmap);
}

QIcon Style::makeBackIcon(const QPalette& palette, qreal dpr)
{
    const int size = 16;
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(palette.color(QPalette::ButtonText), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(4.5, 8), QPointF(11.5, 8));
    p.drawLine(QPointF(7.5, 4.5), QPointF(4.5, 8));
    p.drawLine(QPointF(4.5, 8), QPointF(7.5, 11.5));
    return QIcon(pixmap);
}

QIcon Style::makeCheckIcon(const QColor& color, qreal dpr)
{
    const int size = 16;
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(3.5, 8.5), QPointF(6.5, 11.5));
    p.drawLine(QPointF(6.5, 11.5), QPointF(12.5, 4.5));
    return QIcon(pixmap);
}

QIcon Style::makeChevronIcon(const QPalette& palette, qreal dpr, bool expanded)
{
    const int size = 12;
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    QColor color = palette.color(QPalette::ButtonText);
    color.setAlpha(150);
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (expanded) {
        p.drawLine(QPointF(3.5, 4.5), QPointF(6, 7));
        p.drawLine(QPointF(6, 7), QPointF(8.5, 4.5));
    } else {
        p.drawLine(QPointF(4.5, 3.5), QPointF(7, 6));
        p.drawLine(QPointF(7, 6), QPointF(4.5, 8.5));
    }
    return QIcon(pixmap);
}

QIcon Style::makeClearIcon(const QPalette& palette, qreal dpr)
{
    const int size = 16;
    QColor color = palette.color(QPalette::ButtonText);
    color.setAlpha(180);
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(5, 5), QPointF(11, 11));
    p.drawLine(QPointF(11, 5), QPointF(5, 11));
    return QIcon(pixmap);
}

QIcon Style::makeEllipsisIcon(const QPalette& palette, qreal dpr)
{
    const int size = 16;
    QColor color = palette.color(QPalette::ButtonText);
    color.setAlpha(180);
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(color);
    p.setPen(Qt::NoPen);
    for (int x : { 5, 8, 11 })
        p.drawEllipse(QPointF(x, size / 2.0), 1.2, 1.2);
    return QIcon(pixmap);
}

QIcon Style::makeGlyphIcon(char16_t glyph, const QPalette& palette, qreal dpr, bool badge)
{
    // Font Awesome like the Sentry desktop crash reporter
    static const QString family = QFontDatabase::applicationFontFamilies(
        QFontDatabase::addApplicationFont(QStringLiteral(":/assets/fontawesome/fa-solid-900.otf"))).value(0);
    QFont font(family);
    font.setPixelSize(14);
    font.setStyleStrategy(QFont::NoFontMerging);

    const int size = 16;
    auto render = [&](const QColor& color) {
        QPixmap pixmap(size * dpr, size * dpr);
        pixmap.setDevicePixelRatio(dpr);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setFont(font);
        p.setPen(color);
        p.drawText(QRect(0, 0, size, size), Qt::AlignCenter, QString(QChar(glyph)));
        if (badge) {
            // a dot cut out of the glyph's corner
            const QPointF center(size - 3, 3);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.setBrush(Qt::black);
            p.drawEllipse(center, 4.5, 4.5);
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            p.setBrush(palette.color(QPalette::Highlight));
            p.drawEllipse(center, 3, 3);
        }
        return pixmap;
    };
    // dimmed like the segmented button text until checked
    const QColor window = palette.color(QPalette::Window);
    const QColor text = palette.color(QPalette::WindowText);
    QIcon icon;
    icon.addPixmap(render(blendedColor(window, text, 120)), QIcon::Normal, QIcon::Off);
    icon.addPixmap(render(text), QIcon::Normal, QIcon::On);
    return icon;
}

QIcon Style::makePlayIcon(const QPalette& palette, qreal dpr)
{
    const int size = 12;
    const QColor color = palette.color(QPalette::Text);
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(color);
    const QPointF triangle[] = { QPointF(4.5, 3), QPointF(9.5, 6), QPointF(4.5, 9) };
    p.drawPolygon(triangle, 3);
    return QIcon(pixmap);
}

QIcon Style::makePlusIcon(const QPalette& palette, qreal dpr)
{
    const int size = 12;
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(palette.color(QPalette::Text), 1.5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(size / 2.0, 2), QPointF(size / 2.0, size - 2));
    p.drawLine(QPointF(2, size / 2.0), QPointF(size - 2, size / 2.0));
    return QIcon(pixmap);
}

QIcon Style::makeRestartIcon(const QPalette& palette, qreal dpr)
{
    const int size = 12;
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(palette.color(QPalette::Text), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawArc(QRectF(2.25, 2.5, 7.5, 7.5), 90 * 16, 300 * 16);
    p.drawLine(QPointF(4.25, 0.75), QPointF(6, 2.5));
    p.drawLine(QPointF(6, 2.5), QPointF(4.25, 4.25));
    return QIcon(pixmap);
}

QIcon Style::makeStatusIcon(bool enabled, qreal dpr)
{
    const int size = 14;
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(
        enabled ? QColor("#34c759") : QColor("#ff453a"),
        2.0,
        Qt::SolidLine,
        Qt::RoundCap,
        Qt::RoundJoin));
    if (enabled) {
        p.drawLine(QPointF(3.0, 7.0), QPointF(6.0, 10.0));
        p.drawLine(QPointF(6.0, 10.0), QPointF(11.5, 4.0));
    } else {
        p.drawLine(QPointF(4.0, 4.0), QPointF(10.0, 10.0));
        p.drawLine(QPointF(10.0, 4.0), QPointF(4.0, 10.0));
    }
    return QIcon(pixmap);
}

QIcon Style::makeStopIcon(const QPalette& palette, qreal dpr)
{
    const int size = 12;
    const QColor color = palette.color(QPalette::Text);
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(color);
    p.drawRect(QRectF(3.75, 3.75, 4.5, 4.5));
    return QIcon(pixmap);
}

QIcon Style::makeUploadIcon(const QPalette& palette, qreal dpr)
{
    const int size = 16;
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(palette.color(QPalette::ButtonText), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(8, 10), QPointF(8, 3.5));
    p.drawLine(QPointF(4.5, 7), QPointF(8, 3.5));
    p.drawLine(QPointF(8, 3.5), QPointF(11.5, 7));
    p.drawLine(QPointF(4.5, 12.5), QPointF(11.5, 12.5));
    return QIcon(pixmap);
}

QIcon Style::makeWarningIcon(const QColor& color, qreal dpr)
{
    const int size = 16;
    QPixmap pixmap(size * dpr, size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF triangle[] = { QPointF(8, 2.5), QPointF(14, 13), QPointF(2, 13) };
    p.drawPolygon(triangle, 3);
    p.drawLine(QPointF(8, 6.5), QPointF(8, 9));
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawEllipse(QPointF(8, 11), 0.9, 0.9);
    return QIcon(pixmap);
}

bool Style::isMacStyle() const
{
    auto detectMacStyle = [style = baseStyle()]() {
        if (!style)
            return false;

        if (style->objectName().compare(QStringLiteral("macos"), Qt::CaseInsensitive) == 0)
            return true;

        return QByteArray(style->metaObject()->className()).contains("QMacStyle");
    };
    static bool res = detectMacStyle();
    return res;
}

int Style::inputHeight(const QWidget* widget) const
{
    if (qobject_cast<const QAbstractSpinBox*>(widget))
        return nativeSpinBoxHeight(nullptr, widget);
    return nativeComboBoxHeight(nullptr, widget);
}

int Style::nativeComboBoxHeight(const QStyleOption* option, const QWidget* widget) const
{
    QStyleOptionComboBox comboOption;
    if (widget) {
        comboOption.initFrom(widget);
    } else if (option) {
        comboOption.direction = option->direction;
        comboOption.fontMetrics = option->fontMetrics;
        comboOption.palette = option->palette;
        comboOption.rect = option->rect;
        comboOption.state = option->state;
    }

    if (const auto* comboBox = qobject_cast<const QComboBox*>(widget))
        comboOption.editable = comboBox->isEditable();
    else
        comboOption.editable = true;

    const QSize comboSize = QProxyStyle::sizeFromContents(CT_ComboBox, &comboOption, QSize(), widget);
    comboOption.rect = QRect(QPoint(), comboSize);
    return QProxyStyle::subElementRect(SE_ComboBoxLayoutItem, &comboOption, widget).height();
}

int Style::nativeSpinBoxHeight(const QStyleOption* option, const QWidget* widget) const
{
    QStyleOptionSpinBox spinOption;
    if (widget) {
        spinOption.initFrom(widget);
    } else if (option) {
        spinOption.direction = option->direction;
        spinOption.fontMetrics = option->fontMetrics;
        spinOption.palette = option->palette;
        spinOption.rect = option->rect;
        spinOption.state = option->state;
    }

    const int frameWidth = QProxyStyle::pixelMetric(PM_SpinBoxFrameWidth, &spinOption, widget);
    return nativeComboBoxHeight(option, widget) + frameWidth * 2;
}

void Style::drawPrimitive(PrimitiveElement element, const QStyleOption* option,
    QPainter* painter, const QWidget* widget) const
{
    if (isMacStyle()
        && (element == PE_PanelLineEdit || element == PE_FrameLineEdit)
        && qobject_cast<const QLineEdit*>(widget) && isComboBoxEditor(widget)) {
        return;
    }
    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

void Style::drawControl(ControlElement element, const QStyleOption* option,
    QPainter* painter, const QWidget* widget) const
{
    // the log panes resize without a visible handle
    if (element == CE_Splitter)
        return;
    QProxyStyle::drawControl(element, option, painter, widget);
}

QRect Style::subElementRect(SubElement element, const QStyleOption* option,
    const QWidget* widget) const
{
    if (isMacStyle()) {
        switch (element) {
        case SE_ComboBoxLayoutItem:
        case SE_SpinBoxLayoutItem:
            if (option) {
                QRect rect = QProxyStyle::subElementRect(element, option, widget);
                rect.setY(option->rect.y());
                rect.setHeight(option->rect.height());
                return rect;
            }
            break;
        default:
            break;
        }
    }
    return QProxyStyle::subElementRect(element, option, widget);
}

void Style::polish(QWidget* widget)
{
    QProxyStyle::polish(widget);
    if (isMacStyle() && isInputWidget(widget)) {
        const int height = inputHeight(widget);
        widget->setMinimumHeight(height);
        widget->setMaximumHeight(height);
    }
}

QSize Style::sizeFromContents(ContentsType type, const QStyleOption* option,
    const QSize& contentsSize, const QWidget* widget) const
{
    QSize size = QProxyStyle::sizeFromContents(type, option, contentsSize, widget);
    if (isMacStyle()) {
        switch (type) {
        case CT_LineEdit:
        case CT_ComboBox:
            size.setHeight(nativeComboBoxHeight(option, widget));
            break;
        case CT_SpinBox:
            size.setHeight(nativeSpinBoxHeight(option, widget));
            break;
        default:
            break;
        }
    }
    return size;
}

QIcon Style::standardIcon(StandardPixmap standardIcon, const QStyleOption* option,
    const QWidget* widget) const
{
    if (standardIcon == SP_LineEditClearButton) {
        const QPalette palette = option ? option->palette : widget ? widget->palette() : QPalette();
        return makeClearIcon(palette, widget ? widget->devicePixelRatioF() : qGuiApp->devicePixelRatio());
    }
    return QProxyStyle::standardIcon(standardIcon, option, widget);
}

int Style::styleHint(StyleHint hint, const QStyleOption* option,
    const QWidget* widget, QStyleHintReturn* returnData) const
{
    if (hint == SH_DialogButtonBox_ButtonsHaveIcons)
        return 0;
    return QProxyStyle::styleHint(hint, option, widget, returnData);
}
