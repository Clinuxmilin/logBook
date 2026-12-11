#include "calendargridwidget.h"
#include "holidayservice.h"

#include <QColor>
#include <QDateTime>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QStyle>
#include <QTimeZone>
#include <QVBoxLayout>

namespace {

// 1900-2100 年农历数据（闰月、大小月、闰月大小）
const int kLunarInfo[] = {
    0x04bd8, 0x04ae0, 0x0a570, 0x054d5, 0x0d260, 0x0d950, 0x16554, 0x056a0, 0x09ad0, 0x055d2,
    0x04ae0, 0x0a5b6, 0x0a4d0, 0x0d250, 0x1d255, 0x0b540, 0x0d6a0, 0x0ada2, 0x095b0, 0x14977,
    0x04970, 0x0a4b0, 0x0b4b5, 0x06a50, 0x06d40, 0x1ab54, 0x02b60, 0x09570, 0x052f2, 0x04970,
    0x06566, 0x0d4a0, 0x0ea50, 0x06e95, 0x05ad0, 0x02b60, 0x186e3, 0x092e0, 0x1c8d7, 0x0c950,
    0x0d4a0, 0x1d8a6, 0x0b550, 0x056a0, 0x1a5b4, 0x025d0, 0x092d0, 0x0d2b2, 0x0a950, 0x0b557,
    0x06ca0, 0x0b550, 0x15355, 0x04da0, 0x0a5b0, 0x14573, 0x052b0, 0x0a9a8, 0x0e950, 0x06aa0,
    0x0aea6, 0x0ab50, 0x04b60, 0x0aae4, 0x0a570, 0x05260, 0x0f263, 0x0d950, 0x05b57, 0x056a0,
    0x096d0, 0x04dd5, 0x04ad0, 0x0a4d0, 0x0d4d4, 0x0d250, 0x0d558, 0x0b540, 0x0b6a0, 0x195a6,
    0x095b0, 0x049b0, 0x0a974, 0x0a4b0, 0x0b27a, 0x06a50, 0x06d40, 0x0af46, 0x0ab60, 0x09570,
    0x04af5, 0x04970, 0x064b0, 0x074a3, 0x0ea50, 0x06b58, 0x055c0, 0x0ab60, 0x096d5, 0x092e0,
    0x0c960, 0x0d954, 0x0d4a0, 0x0da50, 0x07552, 0x056a0, 0x0abb7, 0x025d0, 0x092d0, 0x0cab5,
    0x0a950, 0x0b4a0, 0x0baa4, 0x0ad50, 0x055d9, 0x04ba0, 0x0a5b0, 0x15176, 0x052b0, 0x0a930,
    0x07954, 0x06aa0, 0x0ad50, 0x05b52, 0x04b60, 0x0a6e6, 0x0a4e0, 0x0d260, 0x0ea65, 0x0d530,
    0x05aa0, 0x076a3, 0x096d0, 0x04afb, 0x04ad0, 0x0a4d0, 0x1d0b6, 0x0d250, 0x0d520, 0x0dd45,
    0x0b5a0, 0x056d0, 0x055b2, 0x049b0, 0x0a577, 0x0a4b0, 0x0aa50, 0x1b255, 0x06d20, 0x0ada0,
    0x14b63, 0x09370, 0x049f8, 0x04970, 0x064b0, 0x168a6, 0x0ea50, 0x06b20, 0x1a6c4, 0x0aae0,
    0x0a2e0, 0x0d2e3, 0x0c960, 0x0d557, 0x0d4a0, 0x0da50, 0x05d55, 0x056a0, 0x0a6d0, 0x055d4,
    0x052d0, 0x0a9b8, 0x0a950, 0x0b4a0, 0x0b6a6, 0x0ad50, 0x055a0, 0x0aba4, 0x0a5b0, 0x052b0,
    0x0b273, 0x06930, 0x07337, 0x06aa0, 0x0ad50, 0x14b55, 0x04b60, 0x0a570, 0x054e4, 0x0d160,
    0x0e968, 0x0d520, 0x0daa0, 0x16aa6, 0x056d0, 0x04ae0, 0x0a9d4, 0x0a2d0, 0x0d150, 0x0f252,
    0x0d520};

int lunarLeapMonth(int year)
{
    return kLunarInfo[year - 1900] & 0xf;
}

int lunarLeapDays(int year)
{
    if (lunarLeapMonth(year) == 0)
        return 0;
    return (kLunarInfo[year - 1900] & 0x10000) ? 30 : 29;
}

int lunarMonthDays(int year, int month)
{
    return (kLunarInfo[year - 1900] & (0x10000 >> month)) ? 30 : 29;
}

int lunarYearDays(int year)
{
    int sum = 348;
    for (int bit = 0x8000; bit > 0x8; bit >>= 1) {
        if (kLunarInfo[year - 1900] & bit)
            ++sum;
    }
    return sum + lunarLeapDays(year);
}

struct LunarDate {
    int year = 0;
    int month = 0;
    int day = 0;
    bool leap = false;
};

LunarDate toLunar(const QDate &date)
{
    LunarDate result;
    if (!date.isValid() || date.year() < 1900 || date.year() > 2100)
        return result;

    qint64 offset = QDate(1900, 1, 31).daysTo(date);
    if (offset < 0)
        return result;

    int year = 1900;
    while (year <= 2100) {
        const int days = lunarYearDays(year);
        if (offset < days)
            break;
        offset -= days;
        ++year;
    }
    if (year > 2100)
        return result;

    const int leap = lunarLeapMonth(year);
    bool isLeap = false;
    int month = 1;
    int monthDays = 0;
    for (; month <= 12; ++month) {
        if (leap > 0 && month == leap + 1 && !isLeap) {
            --month;
            isLeap = true;
            monthDays = lunarLeapDays(year);
        } else {
            monthDays = lunarMonthDays(year, month);
        }
        if (offset < monthDays)
            break;
        offset -= monthDays;
        if (isLeap && month == leap + 1)
            isLeap = false;
    }

    result.year = year;
    result.month = month;
    result.day = int(offset) + 1;
    result.leap = isLeap;
    return result;
}

QString lunarText(const QDate &date)
{
    const LunarDate lunar = toLunar(date);
    if (lunar.year == 0)
        return QString();

    static const char *const monthNames[] = {
        "正", "二", "三", "四", "五", "六", "七", "八", "九", "十", "冬", "腊"};
    static const char *const dayNames[] = {
        "初一", "初二", "初三", "初四", "初五", "初六", "初七", "初八", "初九", "初十",
        "十一", "十二", "十三", "十四", "十五", "十六", "十七", "十八", "十九", "二十",
        "廿一", "廿二", "廿三", "廿四", "廿五", "廿六", "廿七", "廿八", "廿九", "三十"};

    if (lunar.day == 1) {
        QString name = QString::fromUtf8(monthNames[lunar.month - 1]) + QStringLiteral("月");
        if (lunar.leap)
            name.prepend(QStringLiteral("闰"));
        return name;
    }
    return QString::fromUtf8(dayNames[lunar.day - 1]);
}

const int kTermInfo[24] = {
    0,      21208,  42467,  63836,  85337,  107014, 128867, 150921,
    173149, 195551, 218072, 240693, 263343, 285989, 308563, 331033,
    353350, 375494, 397447, 419210, 440795, 462224, 483532, 504758};

const char *const kTermNames[24] = {
    "小寒", "大寒", "立春", "雨水", "惊蛰", "春分", "清明", "谷雨",
    "立夏", "小满", "芒种", "夏至", "小暑", "大暑", "立秋", "处暑",
    "白露", "秋分", "寒露", "霜降", "立冬", "小雪", "大雪", "冬至"};

QDate solarTermDate(int year, int index)
{
    if (year < 1900 || year > 2100)
        return QDate();
    const qint64 offsetMs = qint64(31556925974.7 * (year - 1900))
                          + qint64(kTermInfo[index]) * 60000;
    return QDateTime(QDate(1900, 1, 6), QTime(2, 5), QTimeZone::UTC)
        .addMSecs(offsetMs)
        .date();
}

QString solarTermText(const QDate &date)
{
    const int first = (date.month() - 1) * 2;
    if (solarTermDate(date.year(), first) == date)
        return QString::fromUtf8(kTermNames[first]);
    if (solarTermDate(date.year(), first + 1) == date)
        return QString::fromUtf8(kTermNames[first + 1]);
    return QString();
}

void typeColors(AttendanceType type, QColor &foreground, QColor &background)
{
    switch (type) {
    case AttendanceType::NormalWork:
        foreground = QColor(QStringLiteral("#ffffff"));
        background = QColor(QStringLiteral("#cdd6fb"));
        break;
    case AttendanceType::BusinessTrip:
        foreground = QColor(QStringLiteral("#ffffff"));
        background = QColor(QStringLiteral("#14b8a6"));
        break;
    case AttendanceType::Leave:
        foreground = QColor(QStringLiteral("#ffffff"));
        background = QColor(QStringLiteral("#f59e0b"));
        break;
    case AttendanceType::CompensatoryLeave:
        foreground = QColor(QStringLiteral("#ffffff"));
        background = QColor(QStringLiteral("#9b59b6"));
        break;
    case AttendanceType::Overtime:
        foreground = QColor(QStringLiteral("#ffffff"));
        background = QColor(QStringLiteral("#ef4444"));
        break;
    case AttendanceType::OvertimeWork:
        foreground = QColor(QStringLiteral("#ffffff"));
        background = QColor(QStringLiteral("#e11d48"));
        break;
    case AttendanceType::OvertimeTrip:
        foreground = QColor(QStringLiteral("#ffffff"));
        background = QColor(QStringLiteral("#0891b2"));
        break;
    case AttendanceType::Rest:
    case AttendanceType::Auto:
    default:
        foreground = QColor(QStringLiteral("#8a90a3"));
        background = QColor(QStringLiteral("#ffffff"));
        break;
    }
}

void repolish(QWidget *widget)
{
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

} // namespace

DayCell::DayCell(QWidget *parent)
    : QFrame(parent)
{
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(100, 64);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(1);

    auto *topRow = new QHBoxLayout;
    topRow->setSpacing(4);
    m_dayLabel = new QLabel(this);
    m_dayLabel->setObjectName(QStringLiteral("dayNum"));
    m_badgeLabel = new QLabel(this);
    m_badgeLabel->setObjectName(QStringLiteral("dayBadge"));
    m_badgeLabel->setFixedSize(14, 14);
    m_badgeLabel->setAlignment(Qt::AlignCenter);
    m_badgeLabel->hide();
    m_dotLabel = new QLabel(this);
    m_dotLabel->setObjectName(QStringLiteral("dayDot"));
    m_dotLabel->setFixedSize(7, 7);
    topRow->addWidget(m_dayLabel);
    topRow->addWidget(m_badgeLabel);
    topRow->addStretch();
    topRow->addWidget(m_dotLabel);
    layout->addLayout(topRow);
    layout->addStretch();

    m_subTextLabel = new QLabel(this);
    m_subTextLabel->setObjectName(QStringLiteral("daySub"));
    m_subTextLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_subTextLabel, 0, Qt::AlignHCenter);

    m_typeLabel = new QLabel(this);
    m_typeLabel->setObjectName(QStringLiteral("dayType"));
    m_typeLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_typeLabel, 0, Qt::AlignHCenter);
    layout->addStretch();
}

void DayCell::setInfo(const QDate &date, bool inMonth, AttendanceType type,
                      const QString &subText, bool isToday, bool selected, bool hasMark,
                      bool legalHoliday, bool weekendRest, bool makeupWorkday, bool showType)
{
    m_date = date;
    m_dayLabel->setText(QString::number(date.day()));
    m_subTextLabel->setText(subText);

    // 万年历风格：白底；本月深色加粗，非本月淡色；周末与节假日红字
    if (!inMonth)
        m_dayLabel->setStyleSheet(legalHoliday || weekendRest
                                      ? QStringLiteral("color:#f2bcbc; font-weight:600;")
                                      : QStringLiteral("color:#c5cbd6;"));
    else if (legalHoliday || weekendRest)
        m_dayLabel->setStyleSheet(QStringLiteral("color:#e03c3c; font-weight:700;"));
    else
        m_dayLabel->setStyleSheet(QStringLiteral("color:#1f2430; font-weight:600;"));

    // 节假日名称红色，其余（农历/节气）灰色
    if (legalHoliday)
        m_subTextLabel->setStyleSheet(inMonth ? QStringLiteral("color:#d64a4a; font-weight:600;")
                                              : QStringLiteral("color:#f0c2c2;"));
    else
        m_subTextLabel->setStyleSheet(inMonth ? QStringLiteral("color:#8a92a3;")
                                              : QStringLiteral("color:#c5cbd6;"));

    // 节假日“休”、补班“班”角标
    if (legalHoliday) {
        m_badgeLabel->setText(QStringLiteral("休"));
        m_badgeLabel->setStyleSheet(
            inMonth
                ? QStringLiteral("color:#ffffff; background-color:#e03c3c;"
                                 "border-radius:4px; font-size:9px; font-weight:700;")
                : QStringLiteral("color:#ffffff; background-color:#f2b9b9;"
                                 "border-radius:4px; font-size:9px; font-weight:700;"));
        m_badgeLabel->show();
    } else if (makeupWorkday) {
        m_badgeLabel->setText(QStringLiteral("班"));
        m_badgeLabel->setStyleSheet(
            inMonth
                ? QStringLiteral("color:#ffffff; background-color:#3b6fe0;"
                                 "border-radius:4px; font-size:9px; font-weight:700;")
                : QStringLiteral("color:#ffffff; background-color:#bccbee;"
                                 "border-radius:4px; font-size:9px; font-weight:700;"));
        m_badgeLabel->show();
    } else {
        m_badgeLabel->hide();
    }

    setProperty("outMonth", !inMonth);
    setProperty("today", isToday);
    setProperty("selected", selected);
    setProperty("holiday", legalHoliday);
    setProperty("weekend", weekendRest);
    setProperty("attn", inMonth ? attendanceKey(type) : QStringLiteral("none"));

    m_dotLabel->setVisible(inMonth && hasMark);

    if (inMonth && showType) {
        QColor foreground;
        QColor background;
        typeColors(type, foreground, background);

        m_typeLabel->setText(attendanceDisplayName(type));
        m_typeLabel->setStyleSheet(
            QStringLiteral("color:%1; background-color:%2; border-radius:9px;"
                           "padding:2px 8px; font-size:11px;")
                .arg(foreground.name(), background.name()));
        m_typeLabel->show();
    } else {
        m_typeLabel->hide();
    }

    repolish(this);
    repolish(m_dotLabel);
}

void DayCell::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_date.isValid())
        emit clicked(m_date);
    QFrame::mousePressEvent(event);
}

CalendarGridWidget::CalendarGridWidget(DataStore *store, HolidayService *holidays, QWidget *parent)
    : QWidget(parent)
    , m_store(store)
    , m_holidays(holidays)
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    buildUi();
}

void CalendarGridWidget::buildUi()
{
    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(8);

    const QStringList headers = {
        QStringLiteral("一"), QStringLiteral("二"), QStringLiteral("三"),
        QStringLiteral("四"), QStringLiteral("五"), QStringLiteral("六"),
        QStringLiteral("日")};

    for (int column = 0; column < headers.size(); ++column) {
        auto *header = new QLabel(headers.at(column), this);
        header->setObjectName(QStringLiteral("weekHeader"));
        header->setAlignment(Qt::AlignCenter);
        header->setProperty("weekend", column >= 5);
        header->setFixedHeight(22);
        grid->addWidget(header, 0, column);
    }

    for (int row = 0; row < 6; ++row) {
        for (int column = 0; column < 7; ++column) {
            auto *cell = new DayCell(this);
            connect(cell, &DayCell::clicked, this, &CalendarGridWidget::dateClicked);
            grid->addWidget(cell, row + 1, column);
            m_cells.append(cell);
        }
    }
}

void CalendarGridWidget::setMonth(int year, int month)
{
    while (month < 1) {
        month += 12;
        --year;
    }
    while (month > 12) {
        month -= 12;
        ++year;
    }
    m_year = year;
    m_month = month;
    refresh();
}

void CalendarGridWidget::setSelectedDate(const QDate &date)
{
    m_selected = date;
    refresh();
}

void CalendarGridWidget::refresh()
{
    if (m_year <= 0 || m_month < 1 || m_month > 12)
        return;

    const QDate firstDay(m_year, m_month, 1);
    const QDate start = firstDay.addDays(-(firstDay.dayOfWeek() - 1));
    const QDate today = QDate::currentDate();

    for (int index = 0; index < m_cells.size(); ++index) {
        const QDate date = start.addDays(index);
        const bool inMonth = (date.year() == m_year && date.month() == m_month);

        const HolidayInfo holiday = m_holidays->info(date);
        const DayRecord record = m_store->record(date);
        const AttendanceType type = effectiveAttendance(record.type, date, holiday);

        QString subText;
        if (holiday.known && holiday.isHoliday && !holiday.name.isEmpty()) {
            subText = holiday.name;
        } else {
            subText = solarTermText(date);
            if (subText.isEmpty())
                subText = lunarText(date);
        }

        const bool hasMark = !record.note.trimmed().isEmpty() || !record.tasks.isEmpty();
        const bool legalHoliday = holiday.known && holiday.isHoliday;
        const bool makeupWorkday = holiday.known && holiday.isMakeupWorkday;
        // 周六周日为休息日；补班的周末按工作日处理
        const bool weekendRest = date.dayOfWeek() >= 6 && !legalHoliday && !makeupWorkday;
        // 正常工作、按日历自动判定的休息（周末/节假日）不显示胶囊文字
        const bool autoRest = record.type == AttendanceType::Auto && type == AttendanceType::Rest;
        const bool showType = type != AttendanceType::NormalWork && !autoRest;

        m_cells.at(index)->setInfo(date, inMonth, type, subText,
                                   date == today, date == m_selected, hasMark,
                                   legalHoliday, weekendRest, makeupWorkday, showType);
    }
}
