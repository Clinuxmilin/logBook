#include "daydetailpanel.h"
#include "holidayservice.h"

#include <QColor>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QFont>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTextEdit>
#include <QTreeWidget>
#include <QVBoxLayout>

DayDetailPanel::DayDetailPanel(DataStore *store, HolidayService *holidays, QWidget *parent)
    : QWidget(parent)
    , m_store(store)
    , m_holidays(holidays)
{
    buildUi();
}

void DayDetailPanel::buildUi()
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    // 左侧：日期与节假日信息
    auto *infoBox = new QWidget(this);
    auto *infoLayout = new QVBoxLayout(infoBox);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    infoLayout->setSpacing(2);

    m_title = new QLabel(infoBox);
    m_title->setObjectName(QStringLiteral("detailTitle"));
    m_subtitle = new QLabel(infoBox);
    m_subtitle->setObjectName(QStringLiteral("detailSubtitle"));
    infoLayout->addWidget(m_title);
    infoLayout->addWidget(m_subtitle);

    // 考勤类型
    auto *typeLabel = new QLabel(QStringLiteral("出勤类型"), this);
    typeLabel->setObjectName(QStringLiteral("sectionLabel"));

    m_typeCombo = new QComboBox(this);
    m_typeCombo->setObjectName(QStringLiteral("typeCombo"));
    m_typeCombo->setCursor(Qt::PointingHandCursor);
    m_typeCombo->setFixedWidth(170);

    const struct {
        AttendanceType type;
        const char *tip;
    } options[] = {
        {AttendanceType::NormalWork, "工作日正常上班"},
        {AttendanceType::BusinessTrip, "工作日出差"},
        {AttendanceType::Leave, "请假"},
        {AttendanceType::CompensatoryLeave, "调休"},
        {AttendanceType::Overtime, "工作日加班"},
        {AttendanceType::OvertimeWork, "节假日工作，记为加班工作"},
        {AttendanceType::OvertimeTrip, "出差过程中的节假日工作，记为加班出差"},
        {AttendanceType::Rest, "休息"},
    };
    for (const auto &option : options) {
        m_typeCombo->addItem(attendanceDisplayName(option.type), static_cast<int>(option.type));
        m_typeCombo->setItemData(m_typeCombo->count() - 1,
                                 QString::fromUtf8(option.tip), Qt::ToolTipRole);
    }

    // 备注 / 工作任务：弹窗编辑
    m_noteButton = new QPushButton(QStringLiteral("备注"), this);
    m_noteButton->setProperty("role", QStringLiteral("soft"));
    m_noteButton->setCursor(Qt::PointingHandCursor);
    m_noteButton->setToolTip(QStringLiteral("弹出窗口编辑当天备注"));

    m_taskButton = new QPushButton(QStringLiteral("工作任务"), this);
    m_taskButton->setProperty("role", QStringLiteral("soft"));
    m_taskButton->setCursor(Qt::PointingHandCursor);
    m_taskButton->setToolTip(QStringLiteral("弹出窗口管理当天工作任务"));

    auto *resetButton = new QPushButton(QStringLiteral("恢复默认"), this);
    resetButton->setProperty("role", QStringLiteral("mini"));
    resetButton->setCursor(Qt::PointingHandCursor);
    resetButton->setToolTip(QStringLiteral("清除当天的手动考勤、备注和工作任务（含跟踪记录），按日历自动判定"));

    layout->addWidget(infoBox, 1);
    layout->addWidget(typeLabel);
    layout->addWidget(m_typeCombo);
    layout->addSpacing(4);
    layout->addWidget(m_noteButton);
    layout->addWidget(m_taskButton);
    layout->addWidget(resetButton);

    connect(m_typeCombo, &QComboBox::activated, this, [this](int index) {
        applyType(m_typeCombo->itemData(index).toInt());
    });
    connect(m_noteButton, &QPushButton::clicked, this, &DayDetailPanel::openNoteDialog);
    connect(m_taskButton, &QPushButton::clicked, this, &DayDetailPanel::openTaskDialog);
    connect(resetButton, &QPushButton::clicked, this, [this]() {
        if (!m_date.isValid())
            return;

        const auto answer = QMessageBox::question(
            this, QStringLiteral("恢复默认"),
            QStringLiteral("将清除当天的考勤设置、备注和全部工作任务（含跟踪记录），确定吗？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;

        m_store->setAttendance(m_date, AttendanceType::Auto);
        m_store->setNote(m_date, QString());
        m_store->clearTasks(m_date);
        refresh();
    });
}

void DayDetailPanel::setDate(const QDate &date)
{
    m_date = date;
    refresh();
}

void DayDetailPanel::refresh()
{
    if (!m_date.isValid())
        return;

    refreshHolidayInfo();
    updateTypeCombo();
    refreshMarkers();
}

void DayDetailPanel::refreshHolidayInfo()
{
    if (!m_date.isValid())
        return;

    static const char *const weekNames[] = {"一", "二", "三", "四", "五", "六", "日"};
    m_title->setText(QStringLiteral("%1年%2月%3日 星期%4")
                         .arg(m_date.year())
                         .arg(m_date.month())
                         .arg(m_date.day())
                         .arg(QString::fromUtf8(weekNames[m_date.dayOfWeek() - 1])));

    const HolidayInfo holiday = m_holidays->info(m_date);
    const DayRecord record = m_store->record(m_date);
    const AttendanceType effective = effectiveAttendance(record.type, m_date, holiday);

    QStringList parts;
    if (holiday.known && holiday.isHoliday) {
        parts << QStringLiteral("法定节假日：%1").arg(holiday.name);
    } else if (holiday.known && holiday.isMakeupWorkday) {
        parts << QStringLiteral("调休补班：%1").arg(holiday.name);
    } else if (m_date.dayOfWeek() >= 6) {
        parts << QStringLiteral("周末休息日");
    } else {
        parts << QStringLiteral("工作日");
    }

    QString typeText = QStringLiteral("当前：%1").arg(attendanceDisplayName(effective));
    if (record.type == AttendanceType::Auto)
        typeText += QStringLiteral("（按日历自动）");
    parts << typeText;

    m_subtitle->setText(parts.join(QStringLiteral("　·　")));
}

void DayDetailPanel::updateTypeCombo()
{
    if (!m_date.isValid())
        return;

    const DayRecord record = m_store->record(m_date);
    const HolidayInfo holiday = m_holidays->info(m_date);
    const AttendanceType shown = record.type == AttendanceType::Auto
                                     ? effectiveAttendance(record.type, m_date, holiday)
                                     : record.type;

    const int index = m_typeCombo->findData(static_cast<int>(shown));
    if (index < 0)
        return;
    const QSignalBlocker blocker(m_typeCombo);
    m_typeCombo->setCurrentIndex(index);
}

void DayDetailPanel::refreshMarkers()
{
    const DayRecord record = m_store->record(m_date);
    m_noteButton->setText(record.note.trimmed().isEmpty() ? QStringLiteral("备注")
                                                          : QStringLiteral("备注 •"));
    m_taskButton->setText(record.tasks.isEmpty()
                              ? QStringLiteral("工作任务")
                              : QStringLiteral("工作任务 (%1)").arg(record.tasks.size()));
}

void DayDetailPanel::applyType(int type)
{
    if (!m_date.isValid())
        return;

    m_store->setAttendance(m_date, static_cast<AttendanceType>(type));
    updateTypeCombo();
    refreshHolidayInfo();
}

void DayDetailPanel::openNoteDialog()
{
    if (!m_date.isValid())
        return;

    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("appDialog"));
    dialog.setWindowTitle(QStringLiteral("备注 · %1月%2日").arg(m_date.month()).arg(m_date.day()));
    dialog.resize(520, 340);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    auto *hint = new QLabel(QStringLiteral("记录当天的工作内容、说明或备注"), &dialog);
    hint->setObjectName(QStringLiteral("sectionLabel"));

    auto *edit = new QTextEdit(&dialog);
    edit->setObjectName(QStringLiteral("noteEdit"));
    edit->setPlainText(m_store->record(m_date).note);

    auto *footer = new QHBoxLayout;
    auto *cancelButton = new QPushButton(QStringLiteral("取消"), &dialog);
    auto *saveButton = new QPushButton(QStringLiteral("保存"), &dialog);
    cancelButton->setProperty("role", QStringLiteral("mini"));
    saveButton->setProperty("role", QStringLiteral("primary"));
    for (QPushButton *button : {cancelButton, saveButton})
        button->setCursor(Qt::PointingHandCursor);
    footer->addStretch();
    footer->addWidget(cancelButton);
    footer->addWidget(saveButton);

    layout->addWidget(hint);
    layout->addWidget(edit, 1);
    layout->addLayout(footer);

    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(saveButton, &QPushButton::clicked, &dialog, &QDialog::accept);

    if (dialog.exec() == QDialog::Accepted) {
        m_store->setNote(m_date, edit->toPlainText());
        refreshMarkers();
    }
}

void DayDetailPanel::openTaskDialog()
{
    if (!m_date.isValid())
        return;

    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("appDialog"));
    dialog.setWindowTitle(QStringLiteral("工作任务 · %1月%2日").arg(m_date.month()).arg(m_date.day()));
    dialog.resize(540, 420);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("工作任务"), &dialog);
    title->setObjectName(QStringLiteral("sectionLabel"));
    auto *addButton = new QPushButton(QStringLiteral("新增"), &dialog);
    auto *editButton = new QPushButton(QStringLiteral("编辑"), &dialog);
    auto *trackButton = new QPushButton(QStringLiteral("跟踪"), &dialog);
    auto *deleteButton = new QPushButton(QStringLiteral("删除"), &dialog);
    for (QPushButton *button : {addButton, editButton, trackButton, deleteButton}) {
        button->setProperty("role", QStringLiteral("mini"));
        button->setCursor(Qt::PointingHandCursor);
    }
    trackButton->setToolTip(QStringLiteral("为选中任务追加工作跟踪记录（某天做到哪一步）"));
    header->addWidget(title);
    header->addStretch();
    header->addWidget(addButton);
    header->addWidget(editButton);
    header->addWidget(trackButton);
    header->addWidget(deleteButton);
    layout->addLayout(header);

    auto *tree = new QTreeWidget(&dialog);
    tree->setObjectName(QStringLiteral("taskTree"));
    tree->setHeaderHidden(true);
    tree->setIndentation(12);
    tree->setUniformRowHeights(true);
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(tree, 1);

    auto *footer = new QHBoxLayout;
    auto *hint = new QLabel(QStringLiteral("勾选方框标记完成，双击任务可编辑；点击箭头或双击查看跟踪记录"), &dialog);
    hint->setObjectName(QStringLiteral("hintLabel"));
    auto *closeButton = new QPushButton(QStringLiteral("关闭"), &dialog);
    closeButton->setProperty("role", QStringLiteral("primary"));
    closeButton->setCursor(Qt::PointingHandCursor);
    footer->addWidget(hint);
    footer->addStretch();
    footer->addWidget(closeButton);
    layout->addLayout(footer);

    const auto fillList = [this, tree]() {
        const QSignalBlocker blocker(tree);
        tree->clear();

        int index = 0;
        for (const WorkTask &task : m_store->record(m_date).tasks) {
            ++index;
            QString label = QStringLiteral("%1. %2").arg(index).arg(task.text);
            if (!task.logs.isEmpty())
                label += QStringLiteral("（%1 条跟踪）").arg(task.logs.size());

            auto *item = new QTreeWidgetItem(tree);
            item->setText(0, label);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(0, task.done ? Qt::Checked : Qt::Unchecked);
            item->setData(0, Qt::UserRole, task.id);
            if (task.done) {
                QFont font = item->font(0);
                font.setStrikeOut(true);
                item->setFont(0, font);
                item->setForeground(0, QColor(QStringLiteral("#94a3b8")));
            }

            // 跟踪记录作为子项展开显示
            for (const TaskLog &log : task.logs) {
                auto *child = new QTreeWidgetItem(item);
                child->setText(0, QStringLiteral("%1    %2").arg(log.date, log.text));
                child->setFlags(Qt::ItemIsEnabled);
                child->setForeground(0, QColor(QStringLiteral("#7b8494")));
            }
            if (!task.logs.isEmpty())
                item->setExpanded(true);
        }
    };

    // 当前选中的任务（选中跟踪子项时也能定位到所属任务）
    const auto currentTaskId = [tree]() -> QString {
        QTreeWidgetItem *item = tree->currentItem();
        if (item && item->parent())
            item = item->parent();
        return item ? item->data(0, Qt::UserRole).toString() : QString();
    };

    const auto addTask = [this, &dialog, fillList]() {
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(
            &dialog, QStringLiteral("新增工作任务"), QStringLiteral("任务内容："), QString(), &ok);
        if (!ok || text.trimmed().isEmpty())
            return;
        m_store->addTask(m_date, text.trimmed());
        fillList();
        refreshMarkers();
    };

    const auto editTask = [this, &dialog, fillList, currentTaskId]() {
        const QString id = currentTaskId();
        if (id.isEmpty())
            return;

        QString original;
        for (const WorkTask &task : m_store->record(m_date).tasks) {
            if (task.id == id) {
                original = task.text;
                break;
            }
        }

        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(
            &dialog, QStringLiteral("编辑工作任务"), QStringLiteral("任务内容："), original, &ok);
        if (!ok || text.trimmed().isEmpty())
            return;
        m_store->updateTask(m_date, id, text.trimmed());
        fillList();
        refreshMarkers();
    };

    const auto removeTask = [this, &dialog, fillList, currentTaskId]() {
        const QString id = currentTaskId();
        if (id.isEmpty())
            return;

        const auto answer = QMessageBox::question(
            &dialog, QStringLiteral("删除任务"), QStringLiteral("确定删除选中的工作任务吗？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;

        m_store->removeTask(m_date, id);
        fillList();
        refreshMarkers();
    };

    fillList();
    refreshMarkers();

    connect(tree, &QTreeWidget::itemChanged, this, [this, tree](QTreeWidgetItem *item, int) {
        if (!item || item->parent() || !m_date.isValid())
            return;

        const bool done = item->checkState(0) == Qt::Checked;
        m_store->setTaskDone(m_date, item->data(0, Qt::UserRole).toString(), done);

        const QSignalBlocker blocker(tree);
        QFont font = item->font(0);
        font.setStrikeOut(done);
        item->setFont(0, font);
        item->setForeground(0, done ? QColor(QStringLiteral("#94a3b8"))
                                    : QColor(QStringLiteral("#1e293b")));
        refreshMarkers();
    });
    connect(tree, &QTreeWidget::itemDoubleClicked, &dialog,
            [editTask](QTreeWidgetItem *item, int) {
                if (item && item->parent())
                    return; // 跟踪记录行不进入编辑
                editTask();
            });
    connect(addButton, &QPushButton::clicked, &dialog, addTask);
    connect(editButton, &QPushButton::clicked, &dialog, editTask);
    connect(trackButton, &QPushButton::clicked, &dialog, [this, fillList, currentTaskId]() {
        const QString id = currentTaskId();
        if (id.isEmpty())
            return;
        openTrackDialog(id);
        fillList();
        refreshMarkers();
    });
    connect(deleteButton, &QPushButton::clicked, &dialog, removeTask);
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void DayDetailPanel::openTrackDialog(const QString &taskId)
{
    openTaskTrackDialog(this, m_store, m_date, taskId);
}

void openTaskTrackDialog(QWidget *parent, DataStore *store, const QDate &date,
                         const QString &taskId)
{
    QString taskText;
    for (const WorkTask &task : store->record(date).tasks) {
        if (task.id == taskId) {
            taskText = task.text;
            break;
        }
    }
    if (taskText.isEmpty())
        return;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("appDialog"));
    dialog.setWindowTitle(QStringLiteral("工作跟踪 · %1").arg(taskText));
    dialog.resize(540, 420);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    auto *hint = new QLabel(QStringLiteral("按日期记录这项工作的进展，例如“今天完成了接口联调”"), &dialog);
    hint->setObjectName(QStringLiteral("hintLabel"));
    layout->addWidget(hint);

    auto *form = new QHBoxLayout;
    auto *dateEdit = new QDateEdit(QDate::currentDate(), &dialog);
    dateEdit->setCalendarPopup(true);
    dateEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    dateEdit->setFixedWidth(130);
    auto *textEdit = new QLineEdit(&dialog);
    textEdit->setPlaceholderText(QStringLiteral("今天做到哪一步、进度变化…"));
    auto *addButton = new QPushButton(QStringLiteral("追加"), &dialog);
    addButton->setProperty("role", QStringLiteral("primary"));
    addButton->setCursor(Qt::PointingHandCursor);
    form->addWidget(dateEdit);
    form->addWidget(textEdit, 1);
    form->addWidget(addButton);
    layout->addLayout(form);

    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("taskList"));
    layout->addWidget(list, 1);

    auto *footer = new QHBoxLayout;
    auto *summary = new QLabel(&dialog);
    summary->setObjectName(QStringLiteral("hintLabel"));
    auto *deleteButton = new QPushButton(QStringLiteral("删除选中"), &dialog);
    deleteButton->setProperty("role", QStringLiteral("mini"));
    deleteButton->setCursor(Qt::PointingHandCursor);
    auto *closeButton = new QPushButton(QStringLiteral("关闭"), &dialog);
    closeButton->setProperty("role", QStringLiteral("primary"));
    closeButton->setCursor(Qt::PointingHandCursor);
    footer->addWidget(summary);
    footer->addStretch();
    footer->addWidget(deleteButton);
    footer->addWidget(closeButton);
    layout->addLayout(footer);

    const auto refreshList = [store, date, list, taskId, summary]() {
        const QSignalBlocker blocker(list);
        list->clear();

        int count = 0;
        for (const WorkTask &task : store->record(date).tasks) {
            if (task.id != taskId)
                continue;
            count = task.logs.size();
            for (int i = task.logs.size() - 1; i >= 0; --i) {
                const TaskLog &log = task.logs.at(i);
                auto *item = new QListWidgetItem(
                    QStringLiteral("%1    %2").arg(log.date, log.text), list);
                item->setData(Qt::UserRole, log.id);
            }
            break;
        }
        summary->setText(QStringLiteral("共 %1 条跟踪记录").arg(count));
    };

    const auto appendLog = [store, date, taskId, dateEdit, textEdit, refreshList]() {
        const QString text = textEdit->text().trimmed();
        if (text.isEmpty())
            return;
        store->addTaskLog(date, taskId, dateEdit->date(), text);
        textEdit->clear();
        textEdit->setFocus();
        refreshList();
    };

    refreshList();

    QObject::connect(addButton, &QPushButton::clicked, &dialog, appendLog);
    QObject::connect(textEdit, &QLineEdit::returnPressed, &dialog, appendLog);
    QObject::connect(deleteButton, &QPushButton::clicked, &dialog,
            [store, date, taskId, list, refreshList, &dialog]() {
                QListWidgetItem *item = list->currentItem();
                if (!item)
                    return;
                const auto answer = QMessageBox::question(
                    &dialog, QStringLiteral("删除记录"),
                    QStringLiteral("确定删除选中的跟踪记录吗？"),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
                if (answer != QMessageBox::Yes)
                    return;
                store->removeTaskLog(date, taskId,
                                     item->data(Qt::UserRole).toString());
                refreshList();
            });
    QObject::connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}
