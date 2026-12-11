#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include "playground.h"
#include "ui_mainwindow.h"

class QAction;
class QSplitter;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setupPages();
    void setupWheelScrolling();
    void setupLogs();
    void showInitPage();
    void showRuntimePage();
    void updateConsentVisibility();
    void updateConsentStatus(Qt::CheckState state);
    void updateFooterMargins();
    void applyLeftPanelStyles();
    void updateLogo();

    Ui::MainWindow ui;
    QSplitter *m_splitter = nullptr;
};

#endif // MAINWINDOW_H
