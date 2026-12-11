#ifndef CALENDARGRIDWIDGET_H
#define CALENDARGRIDWIDGET_H

#include <QDate>
#include <QFrame>
#include <QVector>
#include <QWidget>

#include "datastore.h"

class QLabel;
class QMouseEvent;
class HolidayService;

// 单个日期格子
class DayCell : public QFrame
{
    Q_OBJECT

public:
    explicit DayCell(QWidget *parent = nullptr);

    void setInfo(const QDate &date, bool inMonth, AttendanceType type,
                 const QString &subText, bool isToday, bool selected, bool hasMark,
                 bool legalHoliday, bool weekendRest, bool makeupWorkday, bool showType);

signals:
    void clicked(const QDate &date);

protected:
    void mousePressEvent(QMouseEvent *event) override;

private:
    QLabel *m_dayLabel;
    QLabel *m_subTextLabel;
    QLabel *m_dotLabel;
    QLabel *m_badgeLabel;
    QLabel *m_typeLabel;
    QDate m_date;
};

// 月历网格（周一为第一列，6 行）
class CalendarGridWidget : public QWidget
{
    Q_OBJECT

public:
    CalendarGridWidget(DataStore *store, HolidayService *holidays, QWidget *parent = nullptr);

    void setMonth(int year, int month);
    void setSelectedDate(const QDate &date);
    QDate selectedDate() const { return m_selected; }
    void refresh();

signals:
    void dateClicked(const QDate &date);

private:
    void buildUi();

    DataStore *m_store;
    HolidayService *m_holidays;
    QVector<DayCell *> m_cells;
    int m_year = 0;
    int m_month = 0;
    QDate m_selected;
};

#endif // CALENDARGRIDWIDGET_H
