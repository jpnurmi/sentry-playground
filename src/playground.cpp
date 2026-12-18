#include "playground.h"
#include "tracing.h"

#if 0 && defined(HAVE_CUDA)
#include "cudacrash.h"
#endif

#include <QtCore/qdatetime.h>
#include <QtCore/qdebug.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qsettings.h>

#include <cmath>
#include <cstdio>
#include <utility>

namespace {

static constexpr auto kOptionsSettingsKey = "init/options";
static constexpr int kAppHangHeartbeatInterval = 100;

sentry_value_t makeAttributes(const QJsonObject& attributes)
{
    sentry_value_t result = sentry_value_new_object();
    for (auto it = attributes.constBegin(); it != attributes.constEnd(); ++it) {
        const QVariant value = it.value().toVariant();
        sentry_value_t native;
        switch (value.typeId()) {
        case QMetaType::Bool:
            native = sentry_value_new_bool(value.toBool());
            break;
        case QMetaType::LongLong:
            native = sentry_value_new_int64(value.toLongLong());
            break;
        case QMetaType::Double:
            native = sentry_value_new_double(value.toDouble());
            break;
        case QMetaType::QString:
            native = sentry_value_new_string(value.toString().toUtf8().constData());
            break;
        default:
            continue;
        }
        sentry_value_set_by_key(result, it.key().toUtf8().constData(),
            sentry_value_new_attribute(native, nullptr));
    }
    return result;
}

QString eventIdString(const sentry_uuid_t& uuid)
{
    if (sentry_uuid_is_nil(&uuid))
        return {};
    char buf[37];
    sentry_uuid_as_string(&uuid, buf);
    // Sentry refers to events by their dashless IDs
    return QString::fromLatin1(buf).remove('-');
}

QStringList runDirectories(const QDir& database)
{
    return database.entryList({ QStringLiteral("*.run") }, QDir::Dirs | QDir::NoDotAndDotDot);
}

const char* loggerLevelName(sentry_level_t level)
{
    switch (level) {
    case SENTRY_LEVEL_TRACE: return "TRACE";
    case SENTRY_LEVEL_DEBUG: return "DEBUG";
    case SENTRY_LEVEL_INFO: return "INFO";
    case SENTRY_LEVEL_WARNING: return "WARN";
    case SENTRY_LEVEL_ERROR: return "ERROR";
    case SENTRY_LEVEL_FATAL: return "FATAL";
    }
    return "UNKNOWN";
}

} // namespace

Playground::Playground(QObject *parent) : QObject{parent}
{
    m_options.load(QSettings().value(kOptionsSettingsKey).toByteArray());
    m_tags.insert("backend", SENTRY_BACKEND);
    m_user.insert("name", "nobody");
    m_user.insert("email", "nobody@example.com");
    m_release = m_options.release;
    m_environment = m_options.environment;
    m_appHangTimer.setInterval(kAppHangHeartbeatInterval);
    connect(&m_appHangTimer, &QTimer::timeout, &sentry_app_hang_heartbeat);
}

void Playground::open(const Options& options)
{
    if (instance()->m_initialized)
        close();

    Playground* playground = instance();
    // queued in order with the log lines
    QMetaObject::invokeMethod(playground, [playground]() {
        emit playground->clientLogStarted();
    }, Qt::QueuedConnection);
    playground->m_options = options;
    playground->m_release = options.release;
    playground->m_environment = options.environment;
    QSettings().setValue(kOptionsSettingsKey, options.save());

    sentry_options_t *opt = playground->m_options.toNative();
    sentry_options_set_before_send(opt, [](sentry_value_t event, sentry_hint_t *hint, void *userdata) {
        if (Playground::instance()->filter()) {
            sentry_value_decref(event);
            return sentry_value_new_null();
        }
        return event;
    }, NULL);

    sentry_options_set_on_crash(opt, [](const sentry_ucontext_t *uctx, sentry_value_t event, sentry_hint_t *hint, void *userdata) {
        if (Playground::instance()->filter()) {
            sentry_value_decref(event);
            return sentry_value_new_null();
        }
        return event;
    }, NULL);

    sentry_options_set_on_crashed_last_run(opt, [](const sentry_envelope_t *envelope, void *userdata) {
        // init is still running, so report the latest crash after it
        sentry_value_t eventId = sentry_envelope_get_header(envelope, "event_id");
        Playground::instance()->m_crashEventId = eventIdString(
            sentry_uuid_from_string(sentry_value_as_string(eventId)));
    }, nullptr);

    sentry_options_set_before_send_log(opt, [](sentry_value_t log, void*) {
        if (Playground::instance()->filter()) {
            sentry_value_decref(log);
            return sentry_value_new_null();
        }
        return log;
    }, nullptr);
    sentry_options_set_before_send_metric(opt, [](sentry_value_t metric, void*) {
        if (Playground::instance()->filter()) {
            sentry_value_decref(metric);
            return sentry_value_new_null();
        }
        return metric;
    }, nullptr);
    sentry_options_set_logger(opt, [](sentry_level_t level, const char* message, va_list args, void*) {
        const QString text = QString::vasprintf(message, args);
        std::fprintf(stderr, "[sentry] %s %s\n", loggerLevelName(level), qPrintable(text));
        const QString line = QStringLiteral("[%1] %2 %3").arg(
            QDateTime::currentDateTime().toString(u"yyyy-MM-dd HH:mm:ss"), loggerLevelName(level), text);
        QMetaObject::invokeMethod(Playground::instance(), [line]() {
            emit Playground::instance()->clientLogged(line);
        }, Qt::QueuedConnection);
    }, nullptr);

    // the daemon logs into the run directory that init creates, and init
    // removes the run directories of the previous runs that it recovers
    const QDir database(options.databasePath.isEmpty() ? QStringLiteral(".sentry-native") : options.databasePath);
    const QString logName = daemonLogName();
    QMap<QString, QString> lastRunLogs;
    if (!logName.isEmpty()) {
        for (const QString& run : runDirectories(database)) {
            QFile file(database.absoluteFilePath(run + '/' + logName));
            lastRunLogs.insert(run, file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString());
        }
    }
    sentry_init(opt);
    if (!logName.isEmpty()) {
        for (const QString& run : runDirectories(database)) {
            if (!lastRunLogs.contains(run))
                playground->m_daemonLogPath = database.absoluteFilePath(run + '/' + logName);
            // still in use by another process
            lastRunLogs.remove(run);
        }
    }

    playground->m_initialized = true;
    playground->m_wasInitialized = true;
    Tracing::setEnabled(options.tracesSampleRate > 0.0);
    if (options.enableAppHangTracking)
        playground->m_appHangTimer.start();

    sentry_uuid_t uuid = sentry_uuid_new_v4();
    char buf[37];
    sentry_uuid_as_string(&uuid, buf);
    buf[36] = '\0';
    sentry_set_fingerprint(buf, NULL);

    playground->reapplyScope();
    emit playground->optionsChanged(playground->m_options);
    emit playground->releaseChanged(playground->m_release);
    emit playground->environmentChanged(playground->m_environment);
    emit playground->offlineChanged(playground->offline());
    for (auto it = lastRunLogs.cbegin(); it != lastRunLogs.cend(); ++it) {
        if (!it.value().isEmpty())
            emit playground->lastRunDaemonLog(database.absoluteFilePath(it.key() + '/' + logName), it.value());
    }
    emit playground->initializedChanged(true);
    if (!playground->m_crashEventId.isEmpty())
        emit playground->crashedLastRun(std::exchange(playground->m_crashEventId, QString()));
}

void Playground::close()
{
    Playground* playground = instance();
    if (!playground->m_initialized)
        return;

    Tracing::setEnabled(false);
    Tracing::flush();
    playground->m_appHangTimer.stop();
    sentry_close();
    playground->m_initialized = false;
    playground->m_daemonLogPath.clear();
    emit playground->initializedChanged(false);
}

void Playground::reinit(const Options& options)
{
    TRACE_FUNCTION();

    close();
    open(options);
}

Playground* Playground::instance()
{
    static Playground playground;
    return &playground;
}

QString Playground::backend()
{
    return SENTRY_BACKEND;
}

QString Playground::daemonLogName()
{
    if (qstrcmp(SENTRY_BACKEND, "native") == 0)
        return QStringLiteral("sentry-daemon.log");
    if (qstrcmp(SENTRY_BACKEND, "crashpad") == 0)
        return QStringLiteral("crashpad-handler.log");
    return {};
}

bool Playground::isInitialized() const
{
    return m_initialized;
}

bool Playground::wasInitialized() const
{
    return m_wasInitialized;
}

Options Playground::options() const
{
    return m_options;
}

QString Playground::daemonLogPath() const
{
    return m_daemonLogPath;
}

bool Playground::worker() const
{
    return m_worker;
}

void Playground::setWorker(bool worker)
{
    TRACE_FUNCTION();

    if (m_worker == worker)
        return;

    m_worker = worker;
    emit workerChanged(worker);
}

bool Playground::filter() const
{
    return m_filter;
}

void Playground::setFilter(bool filter)
{
    TRACE_FUNCTION();

    if (m_filter == filter)
        return;

    m_filter = filter;
    emit filterChanged(filter);
}

bool Playground::offline() const
{
#if SENTRY_SDK_VERSION_AT_LEAST(1, 0, 0)
    return m_initialized && sentry_is_offline();
#else
    return false;
#endif
}

void Playground::setOffline(bool offline)
{
    TRACE_FUNCTION();

    if (!m_initialized || this->offline() == offline)
        return;

#if SENTRY_SDK_VERSION_AT_LEAST(1, 0, 0)
    sentry_set_offline(offline);
    emit offlineChanged(offline);
#endif
}

Qt::CheckState Playground::consent() const
{
    if (!m_initialized)
        return m_consent;

    switch (sentry_user_consent_get()) {
    case SENTRY_USER_CONSENT_GIVEN: return Qt::Checked;
    case SENTRY_USER_CONSENT_REVOKED: return Qt::Unchecked;
    case SENTRY_USER_CONSENT_UNKNOWN:
    default: return Qt::PartiallyChecked;
    }
}

void Playground::setConsent(Qt::CheckState consent)
{
    TRACE_FUNCTION();

    if (this->consent() == consent)
        return;

    m_consent = consent;
    if (!m_initialized) {
        emit consentChanged(consent);
        return;
    }

    applyConsent();
    emit consentChanged(consent);
}

void Playground::applyConsent()
{
    switch (m_consent) {
    case Qt::Checked: sentry_user_consent_give(); break;
    case Qt::Unchecked: sentry_user_consent_revoke(); break;
    case Qt::PartiallyChecked: sentry_user_consent_reset(); break;
    }
}

QStringList Playground::attachments() const
{
    return m_attachments.keys();
}

void Playground::addAttachment(const QString& path)
{
    TRACE_FUNCTION();

    if (path.isEmpty() || m_attachments.contains(path))
        return;
    sentry_uuid_t uuid = sentry_uuid_nil();
    if (m_initialized)
        uuid = sentry_attach_file(path.toUtf8().constData());
    m_attachments.insert(path, uuid);
    emit attachmentsChanged(attachments());
}

void Playground::removeAttachment(const QString& path)
{
    TRACE_FUNCTION();

    auto it = m_attachments.find(path);
    if (it == m_attachments.end())
        return;
    if (m_initialized && !sentry_uuid_is_nil(&it.value()))
        sentry_remove_attachment(it.value());
    m_attachments.erase(it);
    emit attachmentsChanged(attachments());
}

QVariantMap Playground::tags() const
{
    return m_tags;
}

void Playground::setTag(const QString& key, const QString& value)
{
    TRACE_FUNCTION();

    if (m_tags.value(key).toString() == value && m_tags.contains(key))
        return;
    m_tags.insert(key, value);
    if (m_initialized)
        sentry_set_tag(key.toUtf8().constData(), value.toUtf8().constData());
    emit tagsChanged(m_tags);
}

void Playground::removeTag(const QString& key)
{
    TRACE_FUNCTION();

    if (m_tags.remove(key) == 0)
        return;
    if (m_initialized)
        sentry_remove_tag(key.toUtf8().constData());
    emit tagsChanged(m_tags);
}

QVariantMap Playground::contexts() const
{
    return m_contexts;
}

void Playground::setContext(const QString& name, const QString& value)
{
    TRACE_FUNCTION();

    if (m_contexts.value(name).toString() == value && m_contexts.contains(name))
        return;
    m_contexts.insert(name, value);
    if (m_initialized) {
        sentry_value_t object = sentry_value_new_object();
        sentry_value_set_by_key(object, "value",
            sentry_value_new_string(value.toUtf8().constData()));
        sentry_set_context(name.toUtf8().constData(), object);
    }
    emit contextsChanged(m_contexts);
}

void Playground::removeContext(const QString& name)
{
    TRACE_FUNCTION();

    if (m_contexts.remove(name) == 0)
        return;
    if (m_initialized)
        sentry_remove_context(name.toUtf8().constData());
    emit contextsChanged(m_contexts);
}

QVariantMap Playground::user() const
{
    return m_user;
}

void Playground::updateUser(const QString& field, const QString& value)
{
    TRACE_FUNCTION();

    if (m_user.value(field).toString() == value && m_user.contains(field))
        return;
    m_user.insert(field, value);

    if (m_initialized) {
        QByteArray id = m_user.value("id").toString().toUtf8();
        QByteArray name = m_user.value("name").toString().toUtf8();
        QByteArray email = m_user.value("email").toString().toUtf8();
        QByteArray ip = m_user.value("ip_address").toString().toUtf8();
        sentry_set_user(sentry_value_new_user(
            id.isEmpty() ? nullptr : id.constData(),
            name.isEmpty() ? nullptr : name.constData(),
            email.isEmpty() ? nullptr : email.constData(),
            ip.isEmpty() ? nullptr : ip.constData()));
    }

    emit userChanged(m_user);
}

QString Playground::release() const
{
    return m_release;
}

void Playground::setRelease(const QString& release)
{
    TRACE_FUNCTION();

    if (m_release == release)
        return;
    m_release = release;
    m_options.release = release;
    if (m_initialized)
        sentry_set_release(release.toUtf8().constData());
    emit releaseChanged(release);
    emit optionsChanged(m_options);
}

QString Playground::environment() const
{
    return m_environment;
}

void Playground::setEnvironment(const QString& environment)
{
    TRACE_FUNCTION();

    if (m_environment == environment)
        return;
    m_environment = environment;
    m_options.environment = environment;
    if (m_initialized)
        sentry_set_environment(environment.toUtf8().constData());
    emit environmentChanged(environment);
    emit optionsChanged(m_options);
}

bool Playground::session() const
{
    return m_session;
}

void Playground::setSession(bool session)
{
    TRACE_FUNCTION();

    if (m_session == session)
        return;
    m_session = session;
    if (!m_initialized) {
        emit sessionChanged(session);
        return;
    }
    if (session)
        sentry_start_session();
    else
        sentry_end_session();
    emit sessionChanged(session);
}

void Playground::captureMessage(int level, const QString& message)
{
    TRACE_FUNCTION();
    if (!m_initialized)
        return;
    qDebug() << "captureMessage" << level << message;

    sentry_value_t event = sentry_value_new_message_event(
        static_cast<sentry_level_t>(level),
        "sentry-playground",
        message.toUtf8().constData());
    emit eventCaptured(eventIdString(sentry_capture_event(event)));
}

void Playground::captureException(int level, const QString& type, const QString& value)
{
    TRACE_FUNCTION();
    if (!m_initialized)
        return;
    qDebug() << "captureException" << level << type << value;

    const char* levelStr = nullptr;
    switch (static_cast<sentry_level_t>(level)) {
    case SENTRY_LEVEL_TRACE: levelStr = "trace"; break;
    case SENTRY_LEVEL_DEBUG: levelStr = "debug"; break;
    case SENTRY_LEVEL_INFO: levelStr = "info"; break;
    case SENTRY_LEVEL_WARNING: levelStr = "warning"; break;
    case SENTRY_LEVEL_ERROR: levelStr = "error"; break;
    case SENTRY_LEVEL_FATAL: levelStr = "fatal"; break;
    }
    sentry_value_t event = sentry_value_new_event();
    if (levelStr)
        sentry_value_set_by_key(event, "level", sentry_value_new_string(levelStr));
    sentry_value_t exc = sentry_value_new_exception(
        type.toUtf8().constData(),
        value.toUtf8().constData());
    sentry_value_set_stacktrace(exc, nullptr, 0);
    sentry_event_add_exception(event, exc);
    emit eventCaptured(eventIdString(sentry_capture_event(event)));
}

void Playground::captureFeedback(const QString& message, const QString& name, const QString& email)
{
    TRACE_FUNCTION();
    if (!m_initialized)
        return;
    qDebug() << "captureFeedback" << name << email << message;

    QByteArray msg = message.toUtf8();
    QByteArray nm = name.toUtf8();
    QByteArray em = email.toUtf8();
    sentry_value_t feedback = sentry_value_new_feedback(
        msg.constData(),
        em.isEmpty() ? nullptr : em.constData(),
        nm.isEmpty() ? nullptr : nm.constData(),
        nullptr);
    sentry_capture_feedback(feedback);
}

void Playground::reapplyScope()
{
    TRACE_FUNCTION();

    if (!m_initialized)
        return;

    for (auto it = m_tags.constBegin(); it != m_tags.constEnd(); ++it)
        sentry_set_tag(it.key().toUtf8().constData(), it.value().toString().toUtf8().constData());
#if 0 && defined(HAVE_CUDA)
    if (!m_contexts.contains(QStringLiteral("gpu"))) {
        static const CudaCrash::DeviceInfo cudaInfo = CudaCrash::queryDeviceInfo();
        if (cudaInfo.available) {
            auto formatCudaVersion = [](int version) -> QByteArray {
                if (version <= 0)
                    return {};
                return QStringLiteral("%1.%2").arg(version / 1000).arg((version % 1000) / 10).toUtf8();
            };
            sentry_value_t gpu = sentry_value_new_object();
            sentry_value_set_by_key(gpu, "name", sentry_value_new_string(cudaInfo.name));
            sentry_value_set_by_key(gpu, "vendor_name", sentry_value_new_string("NVIDIA"));
            sentry_value_set_by_key(gpu, "memory_size",
                sentry_value_new_int64(static_cast<int64_t>(cudaInfo.totalMemoryMiB)));
            sentry_value_set_by_key(gpu, "api_type", sentry_value_new_string("CUDA"));
            const QByteArray runtimeVer = formatCudaVersion(cudaInfo.runtimeVersion);
            if (!runtimeVer.isEmpty())
                sentry_value_set_by_key(gpu, "version", sentry_value_new_string(runtimeVer.constData()));
            const QByteArray driverVer = formatCudaVersion(cudaInfo.driverVersion);
            if (!driverVer.isEmpty())
                sentry_value_set_by_key(gpu, "driver_version", sentry_value_new_string(driverVer.constData()));
            const QByteArray computeCap = QStringLiteral("%1.%2").arg(cudaInfo.major).arg(cudaInfo.minor).toUtf8();
            sentry_value_set_by_key(gpu, "compute_capability", sentry_value_new_string(computeCap.constData()));
            sentry_value_set_by_key(gpu, "multiprocessor_count",
                sentry_value_new_int32(cudaInfo.multiProcessorCount));
            sentry_set_context("gpu", gpu);
        }
    }
#endif
    for (auto it = m_contexts.constBegin(); it != m_contexts.constEnd(); ++it) {
        sentry_value_t object = sentry_value_new_object();
        sentry_value_set_by_key(object, "value",
            sentry_value_new_string(it.value().toString().toUtf8().constData()));
        sentry_set_context(it.key().toUtf8().constData(), object);
    }
    QByteArray id = m_user.value("id").toString().toUtf8();
    QByteArray name = m_user.value("name").toString().toUtf8();
    QByteArray email = m_user.value("email").toString().toUtf8();
    QByteArray ip = m_user.value("ip_address").toString().toUtf8();
    sentry_set_user(sentry_value_new_user(
        id.isEmpty() ? nullptr : id.constData(),
        name.isEmpty() ? nullptr : name.constData(),
        email.isEmpty() ? nullptr : email.constData(),
        ip.isEmpty() ? nullptr : ip.constData()));
    if (!m_release.isEmpty())
        sentry_set_release(m_release.toUtf8().constData());
    if (!m_environment.isEmpty())
        sentry_set_environment(m_environment.toUtf8().constData());
    applyConsent();
    QMap<QString, sentry_uuid_t> previous = m_attachments;
    m_attachments.clear();
    for (auto it = previous.constBegin(); it != previous.constEnd(); ++it) {
        sentry_uuid_t uuid = sentry_attach_file(it.key().toUtf8().constData());
        m_attachments.insert(it.key(), uuid);
    }
    if (!m_session)
        sentry_end_session();
}

void Playground::addBreadcrumb(const QString& type, int level, const QString& message)
{
    TRACE_FUNCTION();
    if (!m_initialized)
        return;
    qDebug() << "addBreadcrumb" << type << level << message;

    const char* levelStr = nullptr;
    switch (static_cast<sentry_level_t>(level)) {
    case SENTRY_LEVEL_TRACE: levelStr = "trace"; break;
    case SENTRY_LEVEL_DEBUG: levelStr = "debug"; break;
    case SENTRY_LEVEL_INFO: levelStr = "info"; break;
    case SENTRY_LEVEL_WARNING: levelStr = "warning"; break;
    case SENTRY_LEVEL_ERROR: levelStr = "error"; break;
    case SENTRY_LEVEL_FATAL: levelStr = "fatal"; break;
    }
    sentry_value_t crumb = sentry_value_new_breadcrumb(
        type.toUtf8().constData(),
        message.toUtf8().constData());
    if (levelStr)
        sentry_value_set_by_key(crumb, "level", sentry_value_new_string(levelStr));
    sentry_add_breadcrumb(crumb);
}

void Playground::captureLog(int level, const QString& message, const QJsonObject& attributes)
{
    TRACE_FUNCTION();
    if (!m_initialized || message.trimmed().isEmpty())
        return;

    sentry_log(static_cast<sentry_level_t>(level), message.toUtf8().constData(),
        makeAttributes(attributes));
}

void Playground::captureMetric(int type, const QString& name, double value, const QString& unit,
    const QJsonObject& attributes)
{
    TRACE_FUNCTION();
    if (!m_initialized || name.trimmed().isEmpty() || !std::isfinite(value))
        return;

    const QByteArray metricName = name.trimmed().toUtf8();
    const QByteArray metricUnit = unit.trimmed().toUtf8();
    const char* unitName = metricUnit.isEmpty() ? nullptr : metricUnit.constData();
    switch (type) {
    case SENTRY_METRIC_COUNT:
        if (std::trunc(value) != value || value < -0x1p63 || value >= 0x1p63)
            return;
        sentry_metrics_count(metricName.constData(), static_cast<int64_t>(value),
            makeAttributes(attributes));
        break;
    case SENTRY_METRIC_GAUGE:
        sentry_metrics_gauge(metricName.constData(), value, unitName, makeAttributes(attributes));
        break;
    case SENTRY_METRIC_DISTRIBUTION:
        sentry_metrics_distribution(metricName.constData(), value, unitName, makeAttributes(attributes));
        break;
    }
}
