#ifndef DAYDETAILPANEL_H
#define DAYDETAILPANEL_H

#include <QDate>
#include <QWidget>

#include "datastore.h"

class QComboBox;
class QLabel;
class QPushButton;
class HolidayService;

// 打开某个任务的工作跟踪弹窗（按日期追加/删除跟踪记录）
void openTaskTrackDialog(QWidget *parent, DataStore *store, const QDate &date,
                         const QString &taskId);

// 选中日期的详情条：日期信息、考勤类型下拉框，备注与工作任务通过弹窗编辑
class DayDetailPanel : public QWidget
{
    Q_OBJECT

public:
    DayDetailPanel(DataStore *store, HolidayService *holidays, QWidget *parent = nullptr);

    void setDate(const QDate &date);
    void refresh();
    void refreshHolidayInfo();

private:
    void buildUi();
    void updateTypeCombo();
    void refreshMarkers();
    void applyType(int type);
    void openNoteDialog();
    void openTaskDialog();
    void openTrackDialog(const QString &taskId);

    DataStore *m_store;
    HolidayService *m_holidays;
    QDate m_date;

    QLabel *m_title;
    QLabel *m_subtitle;
    QComboBox *m_typeCombo;
    QPushButton *m_noteButton;
    QPushButton *m_taskButton;
};

#endif // DAYDETAILPANEL_H
