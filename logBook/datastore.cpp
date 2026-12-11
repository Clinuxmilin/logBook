#include "datastore.h"
#include "holidayservice.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPair>
#include <QSqlQuery>
#include <QStringList>
#include <QUuid>
#include <QVariant>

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
    , m_connectionName(QStringLiteral("logbook_datastore"))
{
    m_dataDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("data"));
    m_filePath = QDir(m_dataDir).filePath(QStringLiteral("logbook.db"));
}

DataStore::~DataStore()
{
    const QString name = m_connectionName;
    if (m_db.isValid()) {
        if (m_db.isOpen())
            m_db.close();
        m_db = QSqlDatabase();
    }
    if (QSqlDatabase::contains(name))
        QSqlDatabase::removeDatabase(name);
}

bool DataStore::load()
{
    m_days.clear();
    m_pendingDays.clear();

    if (!openDatabase() || !ensureSchema() || !loadDays())
        return false;

    // 旧版单文件 JSON：首次启动自动导入数据库，成功后改名为 .bak 备份
    const QString legacyPath = QDir(m_dataDir).filePath(QStringLiteral("logbook_data.json"));
    if (QFile::exists(legacyPath))
        importLegacyJson(legacyPath);

    return true;
}

bool DataStore::openDatabase()
{
    QDir().mkpath(m_dataDir);
    if (!QSqlDatabase::contains(m_connectionName))
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);

    m_db = QSqlDatabase::database(m_connectionName);
    m_db.setDatabaseName(m_filePath);
    if (!m_db.open())
        return false;

    QSqlQuery query(m_db);
    query.exec(QStringLiteral("PRAGMA foreign_keys = ON"));
    return true;
}

bool DataStore::ensureSchema()
{
    const QStringList statements = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS days ("
                       "date TEXT PRIMARY KEY,"
                       "type TEXT NOT NULL DEFAULT 'auto',"
                       "note TEXT)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS tasks ("
                       "id TEXT PRIMARY KEY,"
                       "day TEXT NOT NULL REFERENCES days(date) ON DELETE CASCADE,"
                       "text TEXT NOT NULL,"
                       "done INTEGER NOT NULL DEFAULT 0)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS task_logs ("
                       "id TEXT PRIMARY KEY,"
                       "task_id TEXT NOT NULL REFERENCES tasks(id) ON DELETE CASCADE,"
                       "date TEXT,"
                       "text TEXT NOT NULL)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_tasks_day ON tasks(day)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_task_logs_task ON task_logs(task_id)")
    };

    for (const QString &sql : statements) {
        QSqlQuery query(m_db);
        if (!query.exec(sql))
            return false;
    }

    QSqlQuery version(m_db);
    version.exec(QStringLiteral("PRAGMA user_version = 1"));
    return true;
}

bool DataStore::loadDays()
{
    {
        QSqlQuery query(m_db);
        if (!query.exec(QStringLiteral("SELECT date, type, note FROM days ORDER BY date")))
            return false;
        while (query.next()) {
            const QDate date = QDate::fromString(query.value(0).toString(), QStringLiteral("yyyy-MM-dd"));
            if (!date.isValid())
                continue;

            DayRecord rec;
            rec.type = attendanceTypeFromKey(query.value(1).toString());
            rec.note = query.value(2).toString();
            m_days.insert(date, rec);
        }
    }

    // 任务按插入顺序（rowid）读回，保证界面上的先后顺序稳定
    QHash<QString, QPair<QDate, int>> taskIndex;
    {
        QSqlQuery query(m_db);
        if (!query.exec(QStringLiteral("SELECT id, day, text, done FROM tasks ORDER BY rowid")))
            return false;
        while (query.next()) {
            const QDate date = QDate::fromString(query.value(1).toString(), QStringLiteral("yyyy-MM-dd"));
            if (!date.isValid() || !m_days.contains(date))
                continue;

            WorkTask task;
            task.id = query.value(0).toString();
            task.text = query.value(2).toString();
            task.done = query.value(3).toBool();
            if (task.id.isEmpty() || task.text.isEmpty())
                continue;

            DayRecord &rec = m_days[date];
            taskIndex.insert(task.id, qMakePair(date, rec.tasks.size()));
            rec.tasks.append(task);
        }
    }

    {
        QSqlQuery query(m_db);
        if (!query.exec(QStringLiteral("SELECT id, task_id, date, text FROM task_logs ORDER BY rowid")))
            return false;
        while (query.next()) {
            const auto found = taskIndex.constFind(query.value(1).toString());
            if (found == taskIndex.constEnd())
                continue;

            TaskLog log;
            log.id = query.value(0).toString();
            log.date = query.value(2).toString();
            log.text = query.value(3).toString();
            if (log.id.isEmpty() || log.text.isEmpty())
                continue;

            m_days[found.value().first].tasks[found.value().second].logs.append(log);
        }
    }

    return true;
}

bool DataStore::importLegacyJson(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;

    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    file.close();
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return false;

    bool allWritten = true;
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

        if (rec.isEmpty())
            continue;

        m_days.insert(date, rec);
        if (!writeDay(date)) {
            m_pendingDays.insert(date.toJulianDay());
            allWritten = false;
        }
    }

    if (!allWritten)
        return false;

    QFile::remove(path + QStringLiteral(".bak"));
    return QFile::rename(path, path + QStringLiteral(".bak"));
}

bool DataStore::writeDay(const QDate &date)
{
    if (!m_db.isOpen())
        return false;

    const QString key = date.toString(QStringLiteral("yyyy-MM-dd"));
    const DayRecord rec = m_days.value(date);

    if (!m_db.transaction())
        return false;

    bool ok = true;
    {
        // 整天先删后写（任务与跟踪记录靠外键级联删除），避免逐条比对
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral("DELETE FROM days WHERE date = ?"));
        query.addBindValue(key);
        ok = query.exec();
    }

    if (ok && !rec.isEmpty()) {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral("INSERT INTO days(date, type, note) VALUES(?, ?, ?)"));
        query.addBindValue(key);
        query.addBindValue(attendanceKey(rec.type));
        query.addBindValue(rec.note);
        ok = query.exec();
    }

    if (ok && !rec.isEmpty()) {
        for (const WorkTask &task : rec.tasks) {
            QSqlQuery query(m_db);
            query.prepare(QStringLiteral("INSERT INTO tasks(id, day, text, done) VALUES(?, ?, ?, ?)"));
            query.addBindValue(task.id);
            query.addBindValue(key);
            query.addBindValue(task.text);
            query.addBindValue(task.done ? 1 : 0);
            if (!query.exec()) {
                ok = false;
                break;
            }

            for (const TaskLog &log : task.logs) {
                QSqlQuery logQuery(m_db);
                logQuery.prepare(QStringLiteral("INSERT INTO task_logs(id, task_id, date, text) VALUES(?, ?, ?, ?)"));
                logQuery.addBindValue(log.id);
                logQuery.addBindValue(task.id);
                logQuery.addBindValue(log.date);
                logQuery.addBindValue(log.text);
                if (!logQuery.exec()) {
                    ok = false;
                    break;
                }
            }
            if (!ok)
                break;
        }
    }

    if (!ok) {
        m_db.rollback();
        return false;
    }
    return m_db.commit();
}

void DataStore::save()
{
    if (!m_db.isOpen())
        return;

    for (auto it = m_pendingDays.begin(); it != m_pendingDays.end();) {
        if (writeDay(QDate::fromJulianDay(*it)))
            it = m_pendingDays.erase(it);
        else
            ++it;
    }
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
    if (writeDay(date))
        m_pendingDays.remove(date.toJulianDay());
    else
        m_pendingDays.insert(date.toJulianDay());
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
