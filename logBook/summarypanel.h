#ifndef SUMMARYPANEL_H
#define SUMMARYPANEL_H

#include <QDate>
#include <QFrame>

class QLabel;
class QHBoxLayout;
class QTreeWidget;
class QPushButton;
class DataStore;
class HolidayService;

// 月度出勤统计与工作任务汇总
class SummaryPanel : public QFrame
{
    Q_OBJECT

public:
    SummaryPanel(DataStore *store, HolidayService *holidays, QWidget *parent = nullptr);

    QSize sizeHint() const override;

    void setMonth(int year, int month);
    void refresh();
    void openColumnDialog(bool doneColumn);

signals:
    void dateActivated(const QDate &date);

private:
    void buildUi();
    QString buildReport() const;
    int fillTree(QTreeWidget *tree, bool done);
    void openTaskDetail(const QDate &date, const QString &taskId, QWidget *dialogParent = nullptr);
    void addEditDeleteButtons(QTreeWidget *tree, QHBoxLayout *layout, QWidget *parent);

    DataStore *m_store;
    HolidayService *m_holidays;
    int m_year = 0;
    int m_month = 0;

    QLabel *m_title;
    QLabel *m_stats;
    QTreeWidget *m_done;
    QTreeWidget *m_unfinished;
    QPushButton *m_copyButton;
};

#endif // SUMMARYPANEL_H
