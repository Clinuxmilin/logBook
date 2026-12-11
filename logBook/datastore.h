#ifndef DATASTORE_H
#define DATASTORE_H

#include <QDate>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

// 考勤类型。Auto 表示未手动设置，按日历（工作日/周末/法定节假日）自动判定。
enum class AttendanceType {
    Auto = 0,
    NormalWork = 1,
    BusinessTrip = 2,
    Leave = 3,
    CompensatoryLeave = 4,
    Overtime = 5,
    Rest = 6,
    OvertimeWork = 7, // 加班工作（节假日工作）
    OvertimeTrip = 8  // 加班出差（出差过程中的节假日工作）
};

QString attendanceKey(AttendanceType type);
AttendanceType attendanceTypeFromKey(const QString &key);
QString attendanceDisplayName(AttendanceType type);

// 工作跟踪记录：某天对该任务做到哪一步、进度变化
struct TaskLog {
    QString id;
    QString date; // yyyy-MM-dd
    QString text;
};

struct WorkTask {
    QString id;
    QString text;
    bool done = false;
    QVector<TaskLog> logs;
};

struct DayRecord {
    AttendanceType type = AttendanceType::Auto;
    QString note;
    QVector<WorkTask> tasks;

    bool isEmpty() const;
};

class HolidayInfo; // 前向声明，定义在 holidayservice.h

// 计算某天的实际考勤类型：手动设置优先，否则按节假日/周末推断。
AttendanceType effectiveAttendance(AttendanceType recorded, const QDate &date, const HolidayInfo &holiday);
// 是否为应出勤日（法定节假日、周末为 false；补班日为 true）。
bool calendarWorkday(const QDate &date, const HolidayInfo &holiday);

// 按天存储的日志数据，持久化到程序目录 data/logbook.db（SQLite 单文件库），便于整体拷贝迁移。
class DataStore : public QObject
{
    Q_OBJECT

public:
    explicit DataStore(QObject *parent = nullptr);
    ~DataStore() override;

    bool load();
    // 兜底：重试此前写入失败的日期（正常修改时已即时写库）。
    void save();
    QString dataFilePath() const { return m_filePath; }

    DayRecord record(const QDate &date) const;
    bool hasRecord(const QDate &date) const;

    void setAttendance(const QDate &date, AttendanceType type);
    void setNote(const QDate &date, const QString &note);
    QString addTask(const QDate &date, const QString &text);
    bool updateTask(const QDate &date, const QString &id, const QString &text);
    bool setTaskDone(const QDate &date, const QString &id, bool done);
    bool removeTask(const QDate &date, const QString &id);
    void clearTasks(const QDate &date);

    // 工作跟踪记录（按任务追加，可记录日期与进度）
    QString addTaskLog(const QDate &date, const QString &taskId, const QDate &logDate, const QString &text);
    bool removeTaskLog(const QDate &date, const QString &taskId, const QString &logId);

signals:
    void dayChanged(const QDate &date);

private:
    bool openDatabase();
    bool ensureSchema();
    bool loadDays();
    bool importLegacyJson(const QString &path);
    bool writeDay(const QDate &date);

    void notify(const QDate &date);
    DayRecord &mutableRecord(const QDate &date);
    void pruneIfEmpty(const QDate &date);

    QMap<QDate, DayRecord> m_days;
    QSet<qint64> m_pendingDays; // 写库失败的日期（儒略日），save() 时重试
    QSqlDatabase m_db;
    QString m_connectionName;
    QString m_dataDir;
    QString m_filePath;
};

#endif // DATASTORE_H
