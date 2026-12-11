#include "holidayservice.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkInformation>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QUrl>

HolidayService::HolidayService(QObject *parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
{
    m_cachePath = QDir(QCoreApplication::applicationDirPath())
                      .filePath(QStringLiteral("data/holiday_cache.json"));
    loadCache();

    // 被动监听网络状态：断网恢复后，对当天尚未同步成功的年份补一次
    if (QNetworkInformation::loadDefaultBackend()) {
        m_networkInfo = QNetworkInformation::instance();
        if (m_networkInfo) {
            connect(m_networkInfo, &QNetworkInformation::reachabilityChanged, this,
                    [this](QNetworkInformation::Reachability reachability) {
                        if (reachability != QNetworkInformation::Reachability::Online)
                            return;
                        for (int year : m_requestedYears)
                            m_failedOn.remove(year);
                        retryPendingYears();
                    });
        }
    }
}

HolidayInfo HolidayService::info(const QDate &date) const
{
    const auto yearIt = m_years.constFind(date.year());
    if (yearIt == m_years.constEnd())
        return HolidayInfo{};

    const auto dayIt = yearIt->constFind(date);
    if (dayIt == yearIt->constEnd())
        return HolidayInfo{};
    return *dayIt;
}

bool HolidayService::hasYear(int year) const
{
    return m_years.contains(year) && !m_years.value(year).isEmpty();
}

void HolidayService::ensureYear(int year)
{
    if (year < 1900 || year > 2200)
        return;

    m_requestedYears.insert(year);

    // 同一年份每个自然日至多自动同步一次；当天失败过也不再自动重试
    if (!needsSync(year) || offline())
        return;
    if (m_fetching.contains(year) || m_failedOn.value(year) == QDate::currentDate())
        return;
    fetchYear(year);
}

void HolidayService::retryYear(int year)
{
    if (year < 1900 || year > 2200)
        return;
    m_requestedYears.insert(year);
    m_failedOn.remove(year);
    if (!m_fetching.contains(year))
        fetchYear(year);
}

bool HolidayService::needsSync(int year) const
{
    return m_lastSync.value(year) != QDate::currentDate();
}

bool HolidayService::offline() const
{
    return m_networkInfo
        && m_networkInfo->reachability() == QNetworkInformation::Reachability::Disconnected;
}

void HolidayService::retryPendingYears()
{
    const QSet<int> years = m_requestedYears;
    for (int year : years)
        ensureYear(year);
}

QString HolidayService::statusText() const
{
    if (!m_fetching.isEmpty())
        return QStringLiteral("正在同步节假日…");
    if (!m_status.isEmpty())
        return m_status;
    if (!m_years.isEmpty())
        return QStringLiteral("节假日数据已就绪");
    return QStringLiteral("节假日未同步");
}

void HolidayService::fetchYear(int year)
{
    m_fetching.insert(year);
    setStatus(QStringLiteral("正在同步 %1 年节假日…").arg(year));

    QNetworkRequest request(
        QUrl(QStringLiteral("https://timor.tech/api/holiday/year/%1").arg(year)));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("LogBook/1.0 (Qt)"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(15000);

    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, year]() {
        reply->deleteLater();
        m_fetching.remove(year);

        const auto fail = [this, year](const QString &message) {
            m_failedOn.insert(year, QDate::currentDate());
            setStatus(message);
        };

        if (reply->error() != QNetworkReply::NoError) {
            fail(QStringLiteral("节假日同步失败，请检查网络后点击“同步”重试"));
            return;
        }

        QJsonParseError error{};
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &error);
        if (error.error != QJsonParseError::NoError || !doc.isObject()) {
            fail(QStringLiteral("节假日数据解析失败，请稍后重试"));
            return;
        }

        const QJsonObject root = doc.object();
        const QJsonObject holidayObj = root.value(QStringLiteral("holiday")).toObject();
        if (root.value(QStringLiteral("code")).toInt(-1) != 0 || holidayObj.isEmpty()) {
            fail(QStringLiteral("%1 年节假日数据暂未发布").arg(year));
            return;
        }

        QMap<QDate, HolidayInfo> days;
        for (auto it = holidayObj.constBegin(); it != holidayObj.constEnd(); ++it) {
            const QJsonObject obj = it.value().toObject();

            QDate date = QDate::fromString(obj.value(QStringLiteral("date")).toString(),
                                           QStringLiteral("yyyy-MM-dd"));
            if (!date.isValid()) {
                // 接口键为 MM-DD，做一次兜底解析
                date = QDate::fromString(QStringLiteral("%1-%2").arg(year).arg(it.key()),
                                         QStringLiteral("yyyy-MM-dd"));
            }
            if (!date.isValid() || date.year() != year)
                continue;

            HolidayInfo info;
            info.known = true;
            info.isHoliday = obj.value(QStringLiteral("holiday")).toBool();
            info.isMakeupWorkday = !info.isHoliday;
            info.name = obj.value(QStringLiteral("name")).toString();
            days.insert(date, info);
        }

        if (days.isEmpty()) {
            fail(QStringLiteral("%1 年节假日数据暂未发布").arg(year));
            return;
        }

        m_years.insert(year, days);
        m_lastSync.insert(year, QDate::currentDate());
        saveCache();
        setStatus(QStringLiteral("%1 年节假日已同步").arg(year));
        emit updated();
    });
}

void HolidayService::loadCache()
{
    QFile file(m_cachePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return;

    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return;

    const QJsonObject yearsObj = doc.object().value(QStringLiteral("years")).toObject();
    for (auto yearIt = yearsObj.constBegin(); yearIt != yearsObj.constEnd(); ++yearIt) {
        bool ok = false;
        const int year = yearIt.key().toInt(&ok);
        if (!ok)
            continue;

        const QJsonObject yearObj = yearIt.value().toObject();
        const QDate lastSync = QDate::fromString(
            yearObj.value(QStringLiteral("lastSync")).toString(),
            QStringLiteral("yyyy-MM-dd"));
        if (lastSync.isValid())
            m_lastSync.insert(year, lastSync);

        QMap<QDate, HolidayInfo> days;
        const QJsonObject daysObj = yearObj.value(QStringLiteral("days")).toObject();
        for (auto dayIt = daysObj.constBegin(); dayIt != daysObj.constEnd(); ++dayIt) {
            const QDate date = QDate::fromString(dayIt.key(), QStringLiteral("yyyy-MM-dd"));
            if (!date.isValid())
                continue;

            const QJsonObject obj = dayIt.value().toObject();
            HolidayInfo info;
            info.known = true;
            info.isHoliday = obj.value(QStringLiteral("holiday")).toBool();
            info.isMakeupWorkday = !info.isHoliday;
            info.name = obj.value(QStringLiteral("name")).toString();
            days.insert(date, info);
        }

        if (!days.isEmpty())
            m_years.insert(year, days);
    }
}

void HolidayService::saveCache()
{
    QDir().mkpath(QFileInfo(m_cachePath).absolutePath());

    QJsonObject yearsObj;
    for (auto yearIt = m_years.constBegin(); yearIt != m_years.constEnd(); ++yearIt) {
        QJsonObject daysObj;
        for (auto dayIt = yearIt->constBegin(); dayIt != yearIt->constEnd(); ++dayIt) {
            QJsonObject obj;
            obj.insert(QStringLiteral("holiday"), dayIt->isHoliday);
            obj.insert(QStringLiteral("name"), dayIt->name);
            daysObj.insert(dayIt.key().toString(QStringLiteral("yyyy-MM-dd")), obj);
        }

        QJsonObject yearObj;
        const QDate lastSync = m_lastSync.value(yearIt.key());
        if (lastSync.isValid())
            yearObj.insert(QStringLiteral("lastSync"),
                           lastSync.toString(QStringLiteral("yyyy-MM-dd")));
        yearObj.insert(QStringLiteral("days"), daysObj);
        yearsObj.insert(QString::number(yearIt.key()), yearObj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("years"), yearsObj);

    QSaveFile file(m_cachePath);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}

void HolidayService::setStatus(const QString &text)
{
    m_status = text;
    emit statusChanged(text);
}
