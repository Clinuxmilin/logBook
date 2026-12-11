#include "datastore.h"
#include "holidayservice.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

QString attendanceKey(AttendanceType type)
{
    switch (type) {
    case AttendanceType::NormalWork:
        return QStringLiteral("normal");
    case AttendanceType::BusinessTrip:
        return QStringLiteral("trip");
    case AttendanceType::Leave:
        return QStringLiteral("leave");
    case AttendanceType::CompensatoryLeave:
        return QStringLiteral("compensatory");
    case AttendanceType::Overtime:
        return QStringLiteral("overtime");
    case AttendanceType::Rest:
        return QStringLiteral("rest");
    case AttendanceType::OvertimeWork:
        return QStringLiteral("overtime_work");
    case AttendanceType::OvertimeTrip:
        return QStringLiteral("overtime_trip");
    case AttendanceType::Auto:
        break;
    }
    return QStringLiteral("auto");
}

AttendanceType attendanceTypeFromKey(const QString &key)
{
    if (key == QLatin1String("normal"))
        return AttendanceType::NormalWork;
    if (key == QLatin1String("trip"))
        return AttendanceType::BusinessTrip;
    if (key == QLatin1String("leave"))
        return AttendanceType::Leave;
    if (key == QLatin1String("compensatory"))
        return AttendanceType::CompensatoryLeave;
    if (key == QLatin1String("overtime"))
        return AttendanceType::Overtime;
    if (key == QLatin1String("rest"))
        return AttendanceType::Rest;
    if (key == QLatin1String("overtime_work"))
        return AttendanceType::OvertimeWork;
    if (key == QLatin1String("overtime_trip"))
        return AttendanceType::OvertimeTrip;
    return AttendanceType::Auto;
}

QString attendanceDisplayName(AttendanceType type)
{
    switch (type) {
    case AttendanceType::NormalWork:
        return QStringLiteral("正常工作");
    case AttendanceType::BusinessTrip:
        return QStringLiteral("出差");
    case AttendanceType::Leave:
        return QStringLiteral("请假");
    case AttendanceType::CompensatoryLeave:
        return QStringLiteral("调休");
    case AttendanceType::Overtime:
        return QStringLiteral("加班");
    case AttendanceType::Rest:
        return QStringLiteral("休息");
    case AttendanceType::OvertimeWork:
        return QStringLiteral("加班工作");
    case AttendanceType::OvertimeTrip:
        return QStringLiteral("加班出差");
    case AttendanceType::Auto:
        break;
    }
    return QStringLiteral("自动");
}

bool DayRecord::isEmpty() const
{
    return type == AttendanceType::Auto && note.trimmed().isEmpty() && tasks.isEmpty();
}

AttendanceType effectiveAttendance(AttendanceType recorded, const QDate &date, const HolidayInfo &holiday)
{
    if (recorded != AttendanceType::Auto)
        return recorded;
    if (holiday.isMakeupWorkday)
        return AttendanceType::NormalWork;
    if (holiday.isHoliday)
        return AttendanceType::Rest;
    if (date.dayOfWeek() >= 6)
        return AttendanceType::Rest;
    return AttendanceType::NormalWork;
}

bool calendarWorkday(const QDate &date, const HolidayInfo &holiday)
{
    if (holiday.isMakeupWorkday)
        return true;
    if (holiday.isHoliday)
        return false;
    return date.dayOfWeek() <= 5;
}

DataStore::DataStore(QObject *parent)
    : QObject(parent)
{
    m_dataDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("data"));
    m_filePath = QDir(m_dataDir).filePath(QStringLiteral("logbook_data.json"));
}

bool DataStore::load()
{
    m_days.clear();

    QFile file(m_filePath);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly))
        return false;

    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return false;

    const QJsonObject days = doc.object().value(QStringLiteral("days")).toObject();
    for (auto it = days.constBegin(); it != days.constEnd(); ++it) {
        const QDate date = QDate::fromString(it.key(), QStringLiteral("yyyy-MM-dd"));
        if (!date.isValid())
            continue;

        const QJsonObject obj = it.value().toObject();
        DayRecord rec;
        rec.type = attendanceTypeFromKey(obj.value(QStringLiteral("type")).toString());
        rec.note = obj.value(QStringLiteral("note")).toString();

        const QJsonArray tasks = obj.value(QStringLiteral("tasks")).toArray();
        for (const QJsonValue &value : tasks) {
            const QJsonObject taskObj = value.toObject();
            WorkTask task;
            task.id = taskObj.value(QStringLiteral("id")).toString();
            task.text = taskObj.value(QStringLiteral("text")).toString();
            task.done = taskObj.value(QStringLiteral("done")).toBool();

            const QJsonArray logs = taskObj.value(QStringLiteral("logs")).toArray();
            for (const QJsonValue &logValue : logs) {
                const QJsonObject logObj = logValue.toObject();
                TaskLog log;
                log.id = logObj.value(QStringLiteral("id")).toString();
                log.date = logObj.value(QStringLiteral("date")).toString();
                log.text = logObj.value(QStringLiteral("text")).toString();
                if (log.id.isEmpty())
                    log.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                if (!log.text.isEmpty())
                    task.logs.append(log);
            }

            if (task.id.isEmpty())
                task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            if (!task.text.isEmpty())
                rec.tasks.append(task);
        }

        if (!rec.isEmpty())
            m_days.insert(date, rec);
    }
    return true;
}

void DataStore::save()
{
    QDir().mkpath(m_dataDir);

    QJsonObject days;
    for (auto it = m_days.constBegin(); it != m_days.constEnd(); ++it) {
        const DayRecord &rec = it.value();
        if (rec.isEmpty())
            continue;

        QJsonObject obj;
        if (rec.type != AttendanceType::Auto)
            obj.insert(QStringLiteral("type"), attendanceKey(rec.type));
        if (!rec.note.isEmpty())
            obj.insert(QStringLiteral("note"), rec.note);

        QJsonArray tasks;
        for (const WorkTask &task : rec.tasks) {
            QJsonObject taskObj;
            taskObj.insert(QStringLiteral("id"), task.id);
            taskObj.insert(QStringLiteral("text"), task.text);
            taskObj.insert(QStringLiteral("done"), task.done);

            if (!task.logs.isEmpty()) {
                QJsonArray logs;
                for (const TaskLog &log : task.logs) {
                    QJsonObject logObj;
                    logObj.insert(QStringLiteral("id"), log.id);
                    logObj.insert(QStringLiteral("date"), log.date);
                    logObj.insert(QStringLiteral("text"), log.text);
                    logs.append(logObj);
                }
                taskObj.insert(QStringLiteral("logs"), logs);
            }

            tasks.append(taskObj);
        }
        if (!tasks.isEmpty())
            obj.insert(QStringLiteral("tasks"), tasks);

        days.insert(it.key().toString(QStringLiteral("yyyy-MM-dd")), obj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("days"), days);

    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}

DayRecord DataStore::record(const QDate &date) const
{
    return m_days.value(date);
}

bool DataStore::hasRecord(const QDate &date) const
{
    return m_days.contains(date);
}

void DataStore::setAttendance(const QDate &date, AttendanceType type)
{
    if (!date.isValid())
        return;
    if (m_days.contains(date) && m_days.value(date).type == type)
        return;

    mutableRecord(date).type = type;
    pruneIfEmpty(date);
    notify(date);
}

void DataStore::setNote(const QDate &date, const QString &note)
{
    if (!date.isValid())
        return;
    if (m_days.contains(date) && m_days.value(date).note == note)
        return;

    mutableRecord(date).note = note;
    pruneIfEmpty(date);
    notify(date);
}

QString DataStore::addTask(const QDate &date, const QString &text)
{
    const QString trimmed = text.trimmed();
    if (!date.isValid() || trimmed.isEmpty())
        return QString();

    WorkTask task;
    task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    task.text = text;
    task.done = false;

    mutableRecord(date).tasks.append(task);
    notify(date);
    return task.id;
}

bool DataStore::updateTask(const QDate &date, const QString &id, const QString &text)
{
    if (!m_days.contains(date) || text.trimmed().isEmpty())
        return false;

    DayRecord &rec = mutableRecord(date);
    for (WorkTask &task : rec.tasks) {
        if (task.id == id) {
            task.text = text;
            notify(date);
            return true;
        }
    }
    return false;
}

bool DataStore::setTaskDone(const QDate &date, const QString &id, bool done)
{
    if (!m_days.contains(date))
        return false;

    DayRecord &rec = mutableRecord(date);
    for (WorkTask &task : rec.tasks) {
        if (task.id == id) {
            if (task.done == done)
                return true;
            task.done = done;
            notify(date);
            return true;
        }
    }
    return false;
}

bool DataStore::removeTask(const QDate &date, const QString &id)
{
    if (!m_days.contains(date))
        return false;

    DayRecord &rec = mutableRecord(date);
    for (int i = 0; i < rec.tasks.size(); ++i) {
        if (rec.tasks.at(i).id == id) {
            rec.tasks.remove(i);
            pruneIfEmpty(date);
            notify(date);
            return true;
        }
    }
    return false;
}

void DataStore::clearTasks(const QDate &date)
{
    if (!m_days.contains(date))
        return;

    DayRecord &rec = mutableRecord(date);
    if (rec.tasks.isEmpty())
        return;

    rec.tasks.clear();
    pruneIfEmpty(date);
    notify(date);
}

QString DataStore::addTaskLog(const QDate &date, const QString &taskId,
                              const QDate &logDate, const QString &text)
{
    const QString trimmed = text.trimmed();
    if (!m_days.contains(date) || trimmed.isEmpty())
        return QString();

    DayRecord &rec = mutableRecord(date);
    for (WorkTask &task : rec.tasks) {
        if (task.id != taskId)
            continue;

        TaskLog log;
        log.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        log.date = (logDate.isValid() ? logDate : QDate::currentDate())
                       .toString(QStringLiteral("yyyy-MM-dd"));
        log.text = trimmed;
        task.logs.append(log);
        notify(date);
        return log.id;
    }
    return QString();
}

bool DataStore::removeTaskLog(const QDate &date, const QString &taskId, const QString &logId)
{
    if (!m_days.contains(date))
        return false;

    DayRecord &rec = mutableRecord(date);
    for (WorkTask &task : rec.tasks) {
        if (task.id != taskId)
            continue;
        for (int i = 0; i < task.logs.size(); ++i) {
            if (task.logs.at(i).id == logId) {
                task.logs.remove(i);
                notify(date);
                return true;
            }
        }
    }
    return false;
}

void DataStore::notify(const QDate &date)
{
    save();
    emit dayChanged(date);
}

DayRecord &DataStore::mutableRecord(const QDate &date)
{
    if (!m_days.contains(date))
        m_days.insert(date, DayRecord{});
    return m_days[date];
}

void DataStore::pruneIfEmpty(const QDate &date)
{
    if (m_days.contains(date) && m_days.value(date).isEmpty())
        m_days.remove(date);
}
