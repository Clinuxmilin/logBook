#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDate>
#include <QMainWindow>

class QLabel;
class QPushButton;
class QFrame;
class CalendarGridWidget;
class DayDetailPanel;
class SummaryPanel;
class DataStore;
class HolidayService;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildUi();
    void applyStyle();
    void showMonth(int year, int month);
    void shiftMonth(int delta);
    void shiftYear(int delta);
    void goToToday();
    void onDateClicked(const QDate &date);
    void selectDate(const QDate &date);
    void updateHolidayStatus();

    DataStore *m_store;
    HolidayService *m_holidays;
    CalendarGridWidget *m_calendar;
    DayDetailPanel *m_detail;
    SummaryPanel *m_summary;
    QLabel *m_monthLabel;
    QLabel *m_holidayStatus;
    QDate m_today;
    int m_year = 0;
    int m_month = 0;
};

#endif // MAINWINDOW_H
