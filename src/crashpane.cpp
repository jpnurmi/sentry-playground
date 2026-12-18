#include "crashpane.h"
#include "crashplugininterface.h"
#ifdef HAVE_CUDA
#include "cudacrash.h"
#endif
#include "playground.h"
#include "style.h"
#include "tracing.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdebug.h>
#include <QtCore/qdir.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qthread.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qmessagebox.h>

#include <stdexcept>

#ifdef Q_OS_LINUX
#include <unistd.h>
#endif

namespace {

constexpr int kThreadStressWorkerCount = 100;
constexpr int kThreadStressStackDepth = 128;
// outlast the app hang watchdog's poll interval and stackwalk
constexpr int kAppHangMargin = 2000;

Q_NEVER_INLINE void holdThreadStressStack(int depth, QMutex* mutex,
                                          QWaitCondition* waitCondition, bool* running)
{
    volatile int keepFrame = depth;
    if (depth > 0) {
        holdThreadStressStack(depth - 1, mutex, waitCondition, running);
    } else {
        QMutexLocker locker(mutex);
        while (*running)
            waitCondition->wait(mutex);
    }

    if (keepFrame < 0)
        qFatal("invalid thread stress stack depth");
}

// inlined rather than tail called, which would drop the caller's frame
Q_ALWAYS_INLINE void busyWait(int ms)
{
    QElapsedTimer timer;
    timer.start();
    while (!timer.hasExpired(ms)) {
        // stay in app code rather than in the clock
        for (volatile int i = 0; i < 100000; ++i) {
        }
    }
}

Q_NEVER_INLINE void longHang()
{
    busyWait(600);
}

Q_NEVER_INLINE void mediumHang()
{
    busyWait(300);
}

// sleeps in steps because a single sleep would be a tail call
Q_NEVER_INLINE void shortHang()
{
    QElapsedTimer timer;
    timer.start();
    while (!timer.hasExpired(150))
        QThread::msleep(10);
}

} // namespace

static void triggerSegfault()
{
    TRACE_FUNCTION();
    qDebug() << "segfault";

    const char *volatile marker = "sentry-playground-rodata-marker";
    (void)marker;

    sentry_crash();
}

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4717)
#endif
static void triggerStackOverflow()
{
    TRACE_FUNCTION();
    qDebug() << "stack overflow";

    alloca(1024);
    triggerStackOverflow();
}
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

static void triggerFastfail()
{
#ifdef Q_OS_WINDOWS
    TRACE_FUNCTION();
    qDebug() << "fastfail";

    __fastfail(77);
#endif
}

static void assertFailure()
{
    TRACE_FUNCTION();
    qDebug() << "assert failure";

    assert(false);
}

static void doAbort()
{
    TRACE_FUNCTION();
    qDebug() << "abort";

    std::abort();
}

static void throwException()
{
    TRACE_FUNCTION();
    qDebug() << "throwException";

    throw std::runtime_error("uncaught C++ exception");
}

static void doHang()
{
    TRACE_FUNCTION();
    qDebug() << "app hang";

    // varying stacks for app hang flamegraphs, with phases spanning several samples
    const int duration = Playground::instance()->options().appHangTimeout + kAppHangMargin;
    QElapsedTimer timer;
    timer.start();
    while (!timer.hasExpired(duration)) {
        longHang();
        mediumHang();
        shortHang();
    }
}

#ifdef HAVE_CUDA
static void recordCudaFault(const CudaCrash::FaultResult& result)
{
    const QByteArray message = QStringLiteral("%1 failed with %2 (%3): %4")
        .arg(QString::fromUtf8(result.operation),
             QString::fromUtf8(result.errorName))
        .arg(result.errorCode)
        .arg(QString::fromUtf8(result.errorString))
        .toUtf8();
    qCritical().noquote() << "cuda:" << message;

    if (Playground::instance()->isInitialized()) {
        sentry_value_t crumb = sentry_value_new_breadcrumb("error", message.constData());
        sentry_value_set_by_key(crumb, "category", sentry_value_new_string("cuda"));
        sentry_value_set_by_key(crumb, "level", sentry_value_new_string("error"));
        sentry_add_breadcrumb(crumb);

        sentry_value_t cudaCtx = sentry_value_new_object();
        sentry_value_set_by_key(cudaCtx, "operation", sentry_value_new_string(result.operation));
        sentry_value_set_by_key(cudaCtx, "error_code", sentry_value_new_int32(result.errorCode));
        sentry_value_set_by_key(cudaCtx, "error_name", sentry_value_new_string(result.errorName));
        sentry_value_set_by_key(cudaCtx, "error_string", sentry_value_new_string(result.errorString));
        sentry_set_context("cuda", cudaCtx);
    }
}

static void triggerCudaIllegalMemoryAccess()
{
    TRACE_FUNCTION();
    qDebug() << "cuda illegal memory access";

    const CudaCrash::FaultResult result = CudaCrash::triggerIllegalMemoryAccess();
    recordCudaFault(result);
    std::abort();
}

static void triggerCudaDeviceTrap()
{
    TRACE_FUNCTION();
    qDebug() << "cuda device trap";

    const CudaCrash::FaultResult result = CudaCrash::triggerDeviceTrap();
    recordCudaFault(result);
    std::abort();
}

static void triggerCudaHostMemcpyFault()
{
    TRACE_FUNCTION();
    qDebug() << "cuda host memcpy fault";

    if (Playground::instance()->isInitialized()) {
        sentry_value_t crumb = sentry_value_new_breadcrumb("error",
            "Invoking cudaMemcpy(HostToDevice) with invalid host pointer");
        sentry_value_set_by_key(crumb, "category", sentry_value_new_string("cuda"));
        sentry_value_set_by_key(crumb, "level", sentry_value_new_string("error"));
        sentry_add_breadcrumb(crumb);
    }

    const CudaCrash::FaultResult result = CudaCrash::triggerHostMemcpyFault();
    recordCudaFault(result);
    std::abort();
}

static void triggerCudaOutOfMemory()
{
    TRACE_FUNCTION();
    qDebug() << "cuda out of memory";

    const CudaCrash::FaultResult result = CudaCrash::triggerOutOfMemory();
    recordCudaFault(result);
    std::abort();
}
#endif

CrashPane::CrashPane(QWidget* parent)
    : QWidget(parent)
{
    ui.setupUi(this);

#ifndef Q_OS_WINDOWS
    ui.fastfailButton->setEnabled(false);
#endif

    Playground* playground = Playground::instance();
    // rarely used toggles behind the ellipsis button
    auto* moreMenu = new QMenu(this);
    moreMenu->setToolTipsVisible(true);
    QAction* threadStressAction = moreMenu->addAction("Threads");
    threadStressAction->setToolTip("Keep 100 worker threads alive with 128 stack frames each");
    threadStressAction->setCheckable(true);
    QAction* filterAction = moreMenu->addAction("Filter");
    filterAction->setCheckable(true);
    filterAction->setChecked(playground->filter());
    QAction* workerAction = moreMenu->addAction("Worker");
    workerAction->setCheckable(true);
    workerAction->setChecked(playground->worker());
    ui.moreButton->setFixedSize(22, 22);
    ui.moreButton->setIconSize(QSize(16, 16));
    ui.moreButton->setToolTip("More options");
    ui.moreButton->setMenu(moreMenu);
    ui.moreButton->setPopupMode(QToolButton::InstantPopup);

    connect(ui.crashButton, &QAbstractButton::clicked, this, [this] { triggerCrash(&triggerSegfault); });
    connect(ui.stackOverflowButton, &QAbstractButton::clicked, this, [this] { triggerCrash(&triggerStackOverflow); });
    connect(ui.fastfailButton, &QAbstractButton::clicked, this, [this] {
        Tracing::flush();
        triggerCrash(&triggerFastfail);
    });
    connect(ui.assertButton, &QAbstractButton::clicked, this, [this] { triggerCrash(&assertFailure); });
    connect(ui.abortButton, &QAbstractButton::clicked, this, [this] { triggerCrash(&doAbort); });
    connect(ui.throwButton, &QAbstractButton::clicked, this, [this] { triggerCrash(&throwException); });
    connect(ui.pluginButton, &QAbstractButton::clicked, this, &CrashPane::triggerPluginCrash);
    connect(ui.appHangButton, &QAbstractButton::clicked, this, &CrashPane::triggerAppHang);

#ifdef HAVE_CUDA
    const CudaCrash::DeviceInfo cudaInfo = CudaCrash::queryDeviceInfo();
    if (cudaInfo.available) {
        auto* cudaMenu = new QMenu(this);
        cudaMenu->setToolTipsVisible(true);

        QAction* illegalAddrAction = cudaMenu->addAction("Illegal memory access");
        illegalAddrAction->setToolTip("Dereference an invalid address in a CUDA kernel and abort");
        connect(illegalAddrAction, &QAction::triggered, this, [this] {
            triggerCrash(&triggerCudaIllegalMemoryAccess);
        });

        QAction* deviceTrapAction = cudaMenu->addAction("Device trap");
        deviceTrapAction->setToolTip("Execute __trap() in a CUDA kernel and abort");
        connect(deviceTrapAction, &QAction::triggered, this, [this] {
            triggerCrash(&triggerCudaDeviceTrap);
        });

        QAction* hostMemcpyAction = cudaMenu->addAction("Host memcpy fault");
        hostMemcpyAction->setToolTip("Pass an invalid host pointer to cudaMemcpy to crash inside the CUDA runtime");
        connect(hostMemcpyAction, &QAction::triggered, this, [this] {
            triggerCrash(&triggerCudaHostMemcpyFault);
        });

        QAction* oomAction = cudaMenu->addAction("Out of memory");
        oomAction->setToolTip("Trigger cudaErrorMemoryAllocation via cudaMalloc and abort");
        connect(oomAction, &QAction::triggered, this, [this] {
            triggerCrash(&triggerCudaOutOfMemory);
        });

        ui.cudaButton->setMenu(cudaMenu);
        const QString runtimeVer = QStringLiteral("%1.%2")
            .arg(cudaInfo.runtimeVersion / 1000)
            .arg((cudaInfo.runtimeVersion % 1000) / 10);
        ui.cudaButton->setToolTip(QStringLiteral("%1 (CUDA %2, %3 MiB)")
            .arg(QString::fromUtf8(cudaInfo.name), runtimeVer)
            .arg(cudaInfo.totalMemoryMiB));
    } else {
        ui.cudaButton->setEnabled(false);
        ui.cudaButton->setToolTip(QStringLiteral("CUDA unavailable: %1")
            .arg(QString::fromUtf8(cudaInfo.error)));
    }
#else
    ui.cudaButton->setEnabled(false);
    ui.cudaButton->setToolTip(QStringLiteral("Built without CUDA support"));
#endif

    m_debugFilesDialog = new DebugFilesDialog(this);
    ui.debugFilesButton->setFixedSize(22, 22);
    ui.debugFilesButton->setIconSize(QSize(14, 14));
    ui.debugFilesButton->setToolTip("Debug files not uploaded");
    // keep the header height while the button is hidden
    QSizePolicy policy = ui.debugFilesButton->sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    ui.debugFilesButton->setSizePolicy(policy);
    connect(ui.debugFilesButton, &QAbstractButton::clicked, this, [this] {
        m_debugFilesDialog->prepareUpload(Playground::instance()->options().dsn);
    });
    connect(m_debugFilesDialog, &DebugFilesDialog::uploadStatusChanged, this, &CrashPane::updateDebugFilesStatus);
    m_debugFilesDialog->refreshUploadStatus();
    updateDebugFilesStatus();
    refreshPaletteStyles();

    connect(workerAction, &QAction::toggled, playground, &Playground::setWorker);
    connect(playground, &Playground::workerChanged, workerAction, &QAction::setChecked);

    connect(filterAction, &QAction::toggled, playground, &Playground::setFilter);
    connect(playground, &Playground::filterChanged, filterAction, &QAction::setChecked);

    connect(threadStressAction, &QAction::toggled,
            this, &CrashPane::setThreadStressEnabled);
}

CrashPane::~CrashPane()
{
    setThreadStressEnabled(false);
}

void CrashPane::triggerPluginCrash()
{
    if (m_crashPlugin.fileName().isEmpty()) {
        m_crashPlugin.setFileName(QDir(QCoreApplication::applicationDirPath()).filePath(CRASH_PLUGIN_FILENAME));
    }

    CrashPluginInterface* plugin = qobject_cast<CrashPluginInterface*>(m_crashPlugin.instance());
    if (!plugin) {
        QMessageBox::critical(this, tr("Plugin error"), m_crashPlugin.errorString());
        return;
    }

    triggerCrash([plugin] { plugin->crash(); });
}

void CrashPane::triggerAppHang()
{
    if (Playground::instance()->worker()) {
        // block the watched main thread on a hung worker
        QThread* worker = QThread::create(&doHang);
        worker->start();
        worker->wait();
        delete worker;
    } else {
        doHang();
    }
}

void CrashPane::triggerCrash(std::function<void()> crashFunction)
{
    if (Playground::instance()->worker()) {
        QThread::create(crashFunction)->start();
    } else {
        crashFunction();
    }
}

void CrashPane::setThreadStressEnabled(bool enabled)
{
    if (enabled == m_threadStressRunning)
        return;

    if (enabled) {
        {
            QMutexLocker locker(&m_threadStressMutex);
            m_threadStressRunning = true;
        }
        m_threadStressWorkers.reserve(kThreadStressWorkerCount);
        for (int i = 0; i < kThreadStressWorkerCount; ++i) {
            QThread* worker = QThread::create([this] {
                holdThreadStressStack(kThreadStressStackDepth, &m_threadStressMutex,
                                      &m_threadStressWaitCondition, &m_threadStressRunning);
            });
            worker->setObjectName(QStringLiteral("crash-stress-%1").arg(i + 1));
            m_threadStressWorkers.push_back(worker);
            worker->start();
        }
        return;
    }

    {
        QMutexLocker locker(&m_threadStressMutex);
        m_threadStressRunning = false;
        m_threadStressWaitCondition.wakeAll();
    }
    for (QThread* worker : m_threadStressWorkers) {
        worker->wait();
        delete worker;
    }
    m_threadStressWorkers.clear();
}

void CrashPane::refreshPaletteStyles()
{
    // the regular circular button, tinted red
    const QColor color("#ff453a");
    QPalette tinted = palette();
    tinted.setColor(QPalette::WindowText, color);
    tinted.setColor(QPalette::ButtonText, color);
    ui.debugFilesButton->setIcon(Style::makeWarningIcon(color, devicePixelRatioF()));
    ui.debugFilesButton->setStyleSheet(Style::circularButtonStyle(tinted));

    ui.moreButton->setIcon(Style::makeEllipsisIcon(palette(), devicePixelRatioF()));
    ui.moreButton->setStyleSheet(Style::circularButtonStyle(palette(), QStringLiteral("background: transparent;"))
        + QStringLiteral("QToolButton::menu-indicator { image: none; }"));
}

void CrashPane::updateDebugFilesStatus()
{
    // only shown when debug files are known to be missing
    ui.debugFilesButton->setVisible(m_debugFilesDialog->uploadStatus() == DebugFilesDialog::UploadStatus::OutOfDate);
}
