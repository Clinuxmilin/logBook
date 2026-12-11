#ifndef HOLIDAYSERVICE_H
#define HOLIDAYSERVICE_H

#include <QDate>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>

class QNetworkAccessManager;
class QNetworkInformation;

struct HolidayInfo {
    bool known = false;          // 是否已从接口/缓存获得该日信息
    bool isHoliday = false;      // 法定节假日（放假）
    bool isMakeupWorkday = false; // 调休补班（周末上班）
    QString name;                // 节假日名称，如“春节”
};

// 联网获取中国法定节假日（timor.tech），并缓存到程序目录 data/holiday_cache.json。
class HolidayService : public QObject
{
    Q_OBJECT

public:
    explicit HolidayService(QObject *parent = nullptr);

    HolidayInfo info(const QDate &date) const;
    bool hasYear(int year) const;
    void ensureYear(int year);   // 每个自然日至多自动同步一次
    void retryYear(int year);    // 手动强制重新同步
    QString statusText() const;

signals:
    void updated();
    void statusChanged(const QString &text);

private:
    void loadCache();
    void saveCache();
    void fetchYear(int year);
    void setStatus(const QString &text);
    bool needsSync(int year) const;
    bool offline() const;
    void retryPendingYears();

    QNetworkAccessManager *m_network;
    QNetworkInformation *m_networkInfo = nullptr;
    QMap<int, QMap<QDate, HolidayInfo>> m_years;
    QMap<int, QDate> m_lastSync;
    QMap<int, QDate> m_failedOn;
    QSet<int> m_requestedYears;
    QSet<int> m_fetching;
    QString m_cachePath;
    QString m_status;
};

#endif // HOLIDAYSERVICE_H
