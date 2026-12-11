#include "summarypanel.h"
#include "datastore.h"
#include "daydetailpanel.h"
#include "holidayservice.h"

#include <QClipboard>
#include <QColor>
#include <QDialog>
#include <QFont>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

// 取当前选中行对应的任务（选中跟踪子项时定位到所属任务）
QPair<QDate, QString> resolveTask(QTreeWidget *tree)
{
    QTreeWidgetItem *item = tree->currentItem();
    if (item && item->parent())
        item = item->parent();
    if (!item)
        return {};
    const QVariant dateValue = item->data(0, Qt::UserRole);
    const QString id = item->data(0, Qt::UserRole + 1).toString();
    if (!dateValue.isValid() || id.isEmpty())
        return {};
    return {dateValue.toDate(), id};
}

} // namespace

SummaryPanel::SummaryPanel(DataStore *store, HolidayService *holidays, QWidget *parent)
    : QFrame(parent)
    , m_store(store)
    , m_holidays(holidays)
{
    setObjectName(QStringLiteral("summaryEmbedded"));
    buildUi();
}

void SummaryPanel::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 6, 12, 8);
    layout->setSpacing(4);

    auto *header = new QHBoxLayout;
    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("summaryTitle"));
    m_copyButton = new QPushButton(QStringLiteral("复制月度汇总"), this);
    m_copyButton->setProperty("role", QStringLiteral("ghost"));
    m_copyButton->setCursor(Qt::PointingHandCursor);
    header->addWidget(m_title);
    header->addStretch();
    header->addWidget(m_copyButton);
    layout->addLayout(header);

    // 上方：月度汇总统计
    m_stats = new QLabel(this);
    m_stats->setObjectName(QStringLiteral("summaryStats"));
    m_stats->setTextFormat(Qt::RichText);
    m_stats->setWordWrap(true);
    m_stats->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    layout->addWidget(m_stats);

    auto *divider = new QFrame(this);
    divider->setObjectName(QStringLiteral("hDivider"));
    divider->setFixedHeight(1);
    layout->addWidget(divider);

    // 下方：左“已完成的工作”，右“未完成的工作与跟踪”
    auto *columns = new QHBoxLayout;
    columns->setSpacing(12);

    const auto makeTree = [this]() {
        auto *tree = new QTreeWidget(this);
        tree->setObjectName(QStringLiteral("taskTree"));
        tree->setHeaderHidden(true);
        tree->setIndentation(14);
        tree->setUniformRowHeights(true);
        tree->setSelectionMode(QAbstractItemView::SingleSelection);
        tree->setMinimumHeight(36);
        return tree;
    };

    auto *doneColumn = new QVBoxLayout;
    doneColumn->setSpacing(4);
    auto *doneHeader = new QHBoxLayout;
    doneHeader->setSpacing(6);
    auto *doneLabel = new QLabel(QStringLiteral("已完成的工作"), this);
    doneLabel->setObjectName(QStringLiteral("sectionLabel"));
    doneLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto *doneDetail = new QPushButton(QStringLiteral("详情"), this);
    auto *doneToggle = new QPushButton(QStringLiteral("标为未完成"), this);
    auto *doneTrack = new QPushButton(QStringLiteral("追加跟踪"), this);
    for (QPushButton *button : {doneDetail, doneToggle, doneTrack}) {
        button->setProperty("role", QStringLiteral("mini"));
        button->setCursor(Qt::PointingHandCursor);
    }
    doneDetail->setToolTip(QStringLiteral("查看选中工作的备注与跟踪记录"));
    doneToggle->setToolTip(QStringLiteral("把选中的工作标记为未完成"));
    doneTrack->setToolTip(QStringLiteral("为选中的工作追加一条跟踪记录"));
    doneHeader->addWidget(doneLabel);
    doneHeader->addStretch();
    doneHeader->addWidget(doneDetail);
    doneHeader->addWidget(doneToggle);
    doneHeader->addWidget(doneTrack);
    m_done = makeTree();
    addEditDeleteButtons(m_done, doneHeader, this);
    doneColumn->addLayout(doneHeader);
    doneColumn->addWidget(m_done, 1);

    auto *vLine = new QFrame(this);
    vLine->setObjectName(QStringLiteral("vDivider"));
    vLine->setFrameShape(QFrame::VLine);
    vLine->setFixedWidth(1);

    auto *unfinishedColumn = new QVBoxLayout;
    unfinishedColumn->setSpacing(4);
    auto *unfinishedHeader = new QHBoxLayout;
    unfinishedHeader->setSpacing(6);
    auto *trackLabel = new QLabel(QStringLiteral("未完成的工作与跟踪"), this);
    trackLabel->setObjectName(QStringLiteral("sectionLabel"));
    trackLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto *unfinishedDetail = new QPushButton(QStringLiteral("详情"), this);
    auto *unfinishedToggle = new QPushButton(QStringLiteral("标为已完成"), this);
    auto *unfinishedTrack = new QPushButton(QStringLiteral("追加跟踪"), this);
    for (QPushButton *button : {unfinishedDetail, unfinishedToggle, unfinishedTrack}) {
        button->setProperty("role", QStringLiteral("mini"));
        button->setCursor(Qt::PointingHandCursor);
    }
    unfinishedDetail->setToolTip(QStringLiteral("查看选中工作的备注与跟踪记录"));
    unfinishedToggle->setToolTip(QStringLiteral("把选中的工作标记为已完成"));
    unfinishedTrack->setToolTip(QStringLiteral("为选中的工作追加一条跟踪记录"));
    unfinishedHeader->addWidget(trackLabel);
    unfinishedHeader->addStretch();
    unfinishedHeader->addWidget(unfinishedDetail);
    unfinishedHeader->addWidget(unfinishedToggle);
    unfinishedHeader->addWidget(unfinishedTrack);
    m_unfinished = makeTree();
    addEditDeleteButtons(m_unfinished, unfinishedHeader, this);
    unfinishedColumn->addLayout(unfinishedHeader);
    unfinishedColumn->addWidget(m_unfinished, 1);

    columns->addLayout(doneColumn, 1);
    columns->addWidget(vLine);
    columns->addLayout(unfinishedColumn, 1);
    layout->addLayout(columns, 1);

    // 选中行对应的任务（选中跟踪子项时定位到所属任务）
    const auto currentTask = [](QTreeWidget *tree) -> QPair<QDate, QString> {
        QTreeWidgetItem *item = tree->currentItem();
        if (item && item->parent())
            item = item->parent();
        if (!item)
            return {};
        const QVariant dateValue = item->data(0, Qt::UserRole);
        const QString id = item->data(0, Qt::UserRole + 1).toString();
        if (!dateValue.isValid() || id.isEmpty())
            return {};
        return {dateValue.toDate(), id};
    };

    connect(doneDetail, &QPushButton::clicked, this, [this]() {
        openColumnDialog(true);
    });
    connect(unfinishedDetail, &QPushButton::clicked, this, [this]() {
        openColumnDialog(false);
    });
    connect(doneToggle, &QPushButton::clicked, this, [this, currentTask]() {
        const auto selected = currentTask(m_done);
        if (selected.second.isEmpty())
            return;
        m_store->setTaskDone(selected.first, selected.second, false);
    });
    connect(doneTrack, &QPushButton::clicked, this, [this, currentTask]() {
        const auto selected = currentTask(m_done);
        if (selected.second.isEmpty())
            return;
        openTaskTrackDialog(this, m_store, selected.first, selected.second);
        refresh();
    });
    connect(unfinishedToggle, &QPushButton::clicked, this, [this, currentTask]() {
        const auto selected = currentTask(m_unfinished);
        if (selected.second.isEmpty())
            return;
        m_store->setTaskDone(selected.first, selected.second, true);
    });
    connect(unfinishedTrack, &QPushButton::clicked, this, [this, currentTask]() {
        const auto selected = currentTask(m_unfinished);
        if (selected.second.isEmpty())
            return;
        openTaskTrackDialog(this, m_store, selected.first, selected.second);
        refresh();
    });

    connect(m_copyButton, &QPushButton::clicked, this, [this]() {
        QGuiApplication::clipboard()->setText(buildReport());
        m_copyButton->setText(QStringLiteral("已复制"));
        QTimer::singleShot(1500, this, [this]() {
            m_copyButton->setText(QStringLiteral("复制月度汇总"));
        });
    });

    for (QTreeWidget *tree : {m_done, m_unfinished}) {
        connect(tree, &QTreeWidget::itemDoubleClicked, this,
                [this](QTreeWidgetItem *item, int) {
                    if (!item)
                        return;
                    if (item->parent())
                        item = item->parent();
                    const QVariant dateValue = item->data(0, Qt::UserRole);
                    const QString id = item->data(0, Qt::UserRole + 1).toString();
                    if (!dateValue.isValid() || id.isEmpty())
                        return;
                    openTaskDetail(dateValue.toDate(), id);
                });
    }
}

void SummaryPanel::setMonth(int year, int month)
{
    m_year = year;
    m_month = month;
    refresh();
}

QSize SummaryPanel::sizeHint() const
{
    // 树控件的默认 sizeHint 很高，会让滚动区误判为内容超高而出现滚动条
    QSize hint = minimumSizeHint();
    hint.setWidth(qMax(hint.width(), 360));
    return hint;
}

void SummaryPanel::refresh()
{
    if (m_year <= 0 || m_month < 1 || m_month > 12)
        return;

    const QDate firstDay(m_year, m_month, 1);
    const int daysInMonth = firstDay.daysInMonth();

    int workdays = 0;
    int counts[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    QVector<QStringList> daysByType(9);
    int totalTasks = 0;
    int doneTasks = 0;
    int unfinishedTasks = 0;

    for (int day = 1; day <= daysInMonth; ++day) {
        const QDate date(m_year, m_month, day);
        const HolidayInfo holiday = m_holidays->info(date);
        const DayRecord record = m_store->record(date);

        if (calendarWorkday(date, holiday))
            ++workdays;

        const AttendanceType effective = effectiveAttendance(record.type, date, holiday);
        counts[static_cast<int>(effective)] += 1;
        daysByType[static_cast<int>(effective)]
            << QStringLiteral("%1月%2日").arg(m_month).arg(day);

        for (const WorkTask &task : record.tasks) {
            ++totalTasks;
            if (task.done)
                ++doneTasks;
            else
                ++unfinishedTasks;
        }
    }

    fillTree(m_done, true);
    fillTree(m_unfinished, false);

    m_title->setText(QStringLiteral("%1年%2月 月度汇总").arg(m_year).arg(m_month));

    const auto daySuffix = [&daysByType](AttendanceType type) {
        const QStringList &days = daysByType.at(static_cast<int>(type));
        if (days.isEmpty())
            return QString();
        return QStringLiteral("（%1）").arg(days.join(QStringLiteral("、")));
    };
    const auto countOf = [&counts](AttendanceType type) {
        return counts[static_cast<int>(type)];
    };

    QStringList statParts;
    statParts << QStringLiteral("<span style='color:#334155'>应出勤 <b>%1</b> 天</span>").arg(workdays);
    statParts << QStringLiteral("<span style='color:#2563eb'>正常工作 <b>%1</b> 天</span>")
                     .arg(countOf(AttendanceType::NormalWork));
    statParts << QStringLiteral("<span style='color:#0f766e'>出差 <b>%1</b> 天%2</span>")
                     .arg(countOf(AttendanceType::BusinessTrip))
                     .arg(daySuffix(AttendanceType::BusinessTrip));
    statParts << QStringLiteral("<span style='color:#c2410c'>请假 <b>%1</b> 天%2</span>")
                     .arg(countOf(AttendanceType::Leave))
                     .arg(daySuffix(AttendanceType::Leave));
    statParts << QStringLiteral("<span style='color:#6d28d9'>调休 <b>%1</b> 天%2</span>")
                     .arg(countOf(AttendanceType::CompensatoryLeave))
                     .arg(daySuffix(AttendanceType::CompensatoryLeave));
    statParts << QStringLiteral("<span style='color:#b91c1c'>加班 <b>%1</b> 天%2</span>")
                     .arg(countOf(AttendanceType::Overtime))
                     .arg(daySuffix(AttendanceType::Overtime));
    statParts << QStringLiteral("<span style='color:#be123c'>加班工作 <b>%1</b> 天%2</span>")
                     .arg(countOf(AttendanceType::OvertimeWork))
                     .arg(daySuffix(AttendanceType::OvertimeWork));
    statParts << QStringLiteral("<span style='color:#0e7490'>加班出差 <b>%1</b> 天%2</span>")
                     .arg(countOf(AttendanceType::OvertimeTrip))
                     .arg(daySuffix(AttendanceType::OvertimeTrip));
    statParts << QStringLiteral("<span style='color:#0f172a'>任务 <b>%1</b> 项，已完成 <b>%2</b> 项，"
                                "未完成 <b>%3</b> 项</span>")
                     .arg(totalTasks)
                     .arg(doneTasks)
                     .arg(unfinishedTasks);
    m_stats->setText(statParts.join(QStringLiteral("　")));
}

QString SummaryPanel::buildReport() const
{
    if (m_year <= 0 || m_month < 1 || m_month > 12)
        return QString();

    const QDate firstDay(m_year, m_month, 1);
    const int daysInMonth = firstDay.daysInMonth();

    int workdays = 0;
    int counts[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    QVector<QStringList> daysByType(9);
    int totalTasks = 0;
    int doneTasks = 0;

    QStringList unfinishedLines;
    QStringList doneLines;
    QStringList noteLines;

    for (int day = 1; day <= daysInMonth; ++day) {
        const QDate date(m_year, m_month, day);
        const HolidayInfo holiday = m_holidays->info(date);
        const DayRecord record = m_store->record(date);

        if (calendarWorkday(date, holiday))
            ++workdays;

        const AttendanceType effective = effectiveAttendance(record.type, date, holiday);
        counts[static_cast<int>(effective)] += 1;
        daysByType[static_cast<int>(effective)]
            << QStringLiteral("%1月%2日").arg(m_month).arg(day);

        for (const WorkTask &task : record.tasks) {
            ++totalTasks;
            if (task.done)
                ++doneTasks;

            QStringList &target = task.done ? doneLines : unfinishedLines;
            target << QStringLiteral("%1月%2日  %3")
                          .arg(date.month())
                          .arg(date.day())
                          .arg(task.text);
            for (const TaskLog &log : task.logs) {
                target << QStringLiteral("    · %1  %2").arg(log.date, log.text);
            }
        }

        if (!record.note.trimmed().isEmpty()) {
            noteLines << QStringLiteral("%1月%2日：%3")
                             .arg(date.month())
                             .arg(date.day(), 2, 10, QLatin1Char('0'))
                             .arg(record.note.trimmed());
        }
    }

    const auto daySuffix = [&daysByType](AttendanceType type) {
        const QStringList &days = daysByType.at(static_cast<int>(type));
        if (days.isEmpty())
            return QString();
        return QStringLiteral("（%1）").arg(days.join(QStringLiteral("、")));
    };

    QStringList report;
    report << QStringLiteral("%1年%2月 工作日志汇总").arg(m_year).arg(m_month);
    report << QStringLiteral("应出勤：%1 天").arg(workdays);
    report << QStringLiteral("正常工作：%1 天").arg(counts[static_cast<int>(AttendanceType::NormalWork)]);
    report << QStringLiteral("出差：%1 天%2").arg(counts[static_cast<int>(AttendanceType::BusinessTrip)]).arg(daySuffix(AttendanceType::BusinessTrip));
    report << QStringLiteral("请假：%1 天%2").arg(counts[static_cast<int>(AttendanceType::Leave)]).arg(daySuffix(AttendanceType::Leave));
    report << QStringLiteral("调休：%1 天%2").arg(counts[static_cast<int>(AttendanceType::CompensatoryLeave)]).arg(daySuffix(AttendanceType::CompensatoryLeave));
    report << QStringLiteral("加班：%1 天%2").arg(counts[static_cast<int>(AttendanceType::Overtime)]).arg(daySuffix(AttendanceType::Overtime));
    report << QStringLiteral("加班工作：%1 天%2").arg(counts[static_cast<int>(AttendanceType::OvertimeWork)]).arg(daySuffix(AttendanceType::OvertimeWork));
    report << QStringLiteral("加班出差：%1 天%2").arg(counts[static_cast<int>(AttendanceType::OvertimeTrip)]).arg(daySuffix(AttendanceType::OvertimeTrip));

    // 出勤情况与工作任务分成两块
    report << QString();
    report << QStringLiteral("工作任务：%1 项，已完成 %2 项，未完成 %3 项")
                  .arg(totalTasks)
                  .arg(doneTasks)
                  .arg(totalTasks - doneTasks);

    report << QStringLiteral("【未完成的工作与跟踪】");
    if (unfinishedLines.isEmpty())
        report << QStringLiteral("（无）");
    else
        report << unfinishedLines;

    report << QString();
    report << QStringLiteral("【已完成的工作】");
    if (doneLines.isEmpty())
        report << QStringLiteral("（无）");
    else
        report << doneLines;

    if (!noteLines.isEmpty()) {
        report << QString();
        report << QStringLiteral("【每日备注】");
        report << noteLines;
    }

    return report.join(QLatin1Char('\n'));
}

void SummaryPanel::openTaskDetail(const QDate &date, const QString &taskId, QWidget *dialogParent)
{
    if (!date.isValid() || taskId.isEmpty())
        return;

    const DayRecord record = m_store->record(date);
    const WorkTask *target = nullptr;
    for (const WorkTask &task : record.tasks) {
        if (task.id == taskId) {
            target = &task;
            break;
        }
    }
    if (!target)
        return;

    QDialog dialog(dialogParent ? dialogParent : this);
    dialog.setObjectName(QStringLiteral("appDialog"));
    dialog.setWindowTitle(QStringLiteral("工作详情"));
    dialog.resize(540, 440);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(10);

    QString meta = QStringLiteral("%1年%2月%3日　%4")
                       .arg(date.year())
                       .arg(date.month())
                       .arg(date.day())
                       .arg(target->done ? QStringLiteral("已完成") : QStringLiteral("未完成"));
    if (!target->logs.isEmpty())
        meta += QStringLiteral("　·　%1 条跟踪").arg(target->logs.size());

    QString html;
    html += QStringLiteral("<div style='font-size:16px; font-weight:700; color:#0f172a;'>%1</div>")
                .arg(target->text.toHtmlEscaped());
    html += QStringLiteral("<div style='margin-top:4px; font-size:12px; color:#7b8494;'>%1</div>")
                .arg(meta);

    if (!record.note.trimmed().isEmpty()) {
        QString note = record.note.trimmed().toHtmlEscaped();
        note.replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
        html += QStringLiteral("<div style='margin-top:14px; font-size:12px; font-weight:600; color:#334155;'>当天备注</div>");
        html += QStringLiteral("<div style='margin-top:3px; font-size:13px; color:#1e293b;'>%1</div>").arg(note);
    }

    html += QStringLiteral("<div style='margin-top:14px; font-size:12px; font-weight:600; color:#334155;'>跟踪记录（%1 条）</div>")
                .arg(target->logs.size());
    if (target->logs.isEmpty()) {
        html += QStringLiteral("<div style='margin-top:3px; font-size:13px; color:#8a92a3;'>暂无跟踪记录。</div>");
    } else {
        for (const TaskLog &log : target->logs) {
            QString text = log.text.toHtmlEscaped();
            text.replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
            html += QStringLiteral("<div style='margin-top:7px; font-size:13px; color:#1e293b;'>"
                                   "<span style='color:#5b7cfa;'>%1</span>　%2</div>")
                        .arg(log.date, text);
        }
    }

    auto *browser = new QTextBrowser(&dialog);
    browser->setObjectName(QStringLiteral("trackBrowser"));
    browser->setOpenLinks(false);
    browser->setHtml(html);
    layout->addWidget(browser, 1);

    auto *footer = new QHBoxLayout;
    auto *jumpButton = new QPushButton(QStringLiteral("跳转到该日期"), &dialog);
    jumpButton->setProperty("role", QStringLiteral("mini"));
    jumpButton->setCursor(Qt::PointingHandCursor);
    auto *closeButton = new QPushButton(QStringLiteral("关闭"), &dialog);
    closeButton->setProperty("role", QStringLiteral("primary"));
    closeButton->setCursor(Qt::PointingHandCursor);
    footer->addWidget(jumpButton);
    footer->addStretch();
    footer->addWidget(closeButton);
    layout->addLayout(footer);

    connect(jumpButton, &QPushButton::clicked, &dialog, [this, date, &dialog]() {
        emit dateActivated(date);
        dialog.accept();
    });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

int SummaryPanel::fillTree(QTreeWidget *tree, bool done)
{
    tree->clear();
    tree->setUpdatesEnabled(false);

    int count = 0;
    const int daysInMonth = QDate(m_year, m_month, 1).daysInMonth();
    for (int day = 1; day <= daysInMonth; ++day) {
        const QDate date(m_year, m_month, day);
        const DayRecord record = m_store->record(date);
        for (const WorkTask &task : record.tasks) {
            if (task.done != done)
                continue;
            ++count;

            QString label = QStringLiteral("%1 %2月%3日  %4")
                                .arg(done ? QStringLiteral("✓") : QStringLiteral("○"))
                                .arg(date.month())
                                .arg(date.day(), 2, 10, QLatin1Char('0'))
                                .arg(task.text);
            if (!task.logs.isEmpty())
                label += QStringLiteral("（%1 条跟踪）").arg(task.logs.size());

            auto *item = new QTreeWidgetItem(tree);
            item->setText(0, label);
            item->setData(0, Qt::UserRole, date);
            item->setData(0, Qt::UserRole + 1, task.id);
            if (done)
                item->setForeground(0, QColor(QStringLiteral("#64748b")));

            for (const TaskLog &log : task.logs) {
                auto *child = new QTreeWidgetItem(item);
                child->setText(0, QStringLiteral("%1    %2").arg(log.date, log.text));
                child->setData(0, Qt::UserRole, date);
                child->setForeground(0, QColor(QStringLiteral("#7b8494")));
            }
            if (!task.logs.isEmpty())
                item->setExpanded(true);
        }
    }

    tree->setUpdatesEnabled(true);

    if (count == 0) {
        auto *empty = new QTreeWidgetItem(tree);
        empty->setText(0, done ? QStringLiteral("本月没有已完成的工作。")
                               : QStringLiteral("本月没有未完成的工作。"));
        empty->setFlags(Qt::ItemIsEnabled);
        empty->setForeground(0, QColor(QStringLiteral("#8a92a3")));
    }
    return count;
}

void SummaryPanel::openColumnDialog(bool doneColumn)
{
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("appDialog"));
    dialog.setWindowTitle(doneColumn
                              ? QStringLiteral("已完成的工作 · %1年%2月").arg(m_year).arg(m_month)
                              : QStringLiteral("未完成的工作与跟踪 · %1年%2月").arg(m_year).arg(m_month));
    dialog.resize(660, 480);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    auto *hint = new QLabel(doneColumn
                                ? QStringLiteral("本月已完成的工作：可标记为未完成、追加跟踪，双击查看详情")
                                : QStringLiteral("本月未完成的工作：可标记为已完成、追加跟踪，双击查看详情"),
                            &dialog);
    hint->setObjectName(QStringLiteral("hintLabel"));
    layout->addWidget(hint);

    auto *tree = new QTreeWidget(&dialog);
    tree->setObjectName(QStringLiteral("taskTree"));
    tree->setHeaderHidden(true);
    tree->setIndentation(14);
    tree->setUniformRowHeights(true);
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(tree, 1);

    auto *bar = new QHBoxLayout;
    auto *countLabel = new QLabel(&dialog);
    countLabel->setObjectName(QStringLiteral("hintLabel"));
    auto *toggleButton = new QPushButton(doneColumn ? QStringLiteral("标为未完成")
                                                    : QStringLiteral("标为已完成"),
                                         &dialog);
    auto *trackButton = new QPushButton(QStringLiteral("追加跟踪"), &dialog);
    auto *closeButton = new QPushButton(QStringLiteral("关闭"), &dialog);
    for (QPushButton *button : {toggleButton, trackButton}) {
        button->setProperty("role", QStringLiteral("mini"));
        button->setCursor(Qt::PointingHandCursor);
    }
    closeButton->setProperty("role", QStringLiteral("primary"));
    closeButton->setCursor(Qt::PointingHandCursor);
    bar->addWidget(countLabel);
    bar->addStretch();
    bar->addWidget(toggleButton);
    bar->addWidget(trackButton);
    addEditDeleteButtons(tree, bar, &dialog);
    bar->addWidget(closeButton);
    layout->addLayout(bar);

    const auto currentTask = [](QTreeWidget *target) -> QPair<QDate, QString> {
        QTreeWidgetItem *item = target->currentItem();
        if (item && item->parent())
            item = item->parent();
        if (!item)
            return {};
        const QVariant dateValue = item->data(0, Qt::UserRole);
        const QString id = item->data(0, Qt::UserRole + 1).toString();
        if (!dateValue.isValid() || id.isEmpty())
            return {};
        return {dateValue.toDate(), id};
    };

    const auto reload = [this, tree, doneColumn, countLabel]() {
        countLabel->setText(QStringLiteral("共 %1 项").arg(fillTree(tree, doneColumn)));
    };
    reload();

    // 编辑/删除/标记/追加跟踪后，弹窗内列表同步刷新
    QObject::connect(m_store, &DataStore::dayChanged, &dialog,
                     [reload](const QDate &) { reload(); });

    connect(toggleButton, &QPushButton::clicked, &dialog,
            [this, tree, doneColumn, currentTask, reload]() {
                const auto selected = currentTask(tree);
                if (selected.second.isEmpty())
                    return;
                m_store->setTaskDone(selected.first, selected.second, !doneColumn);
                reload();
            });
    connect(trackButton, &QPushButton::clicked, &dialog,
            [this, tree, &dialog, currentTask, reload]() {
                const auto selected = currentTask(tree);
                if (selected.second.isEmpty())
                    return;
                openTaskTrackDialog(&dialog, m_store, selected.first, selected.second);
                reload();
            });
    connect(tree, &QTreeWidget::itemDoubleClicked, &dialog,
            [this, &dialog](QTreeWidgetItem *item, int) {
                if (!item)
                    return;
                if (item->parent())
                    item = item->parent();
                const QVariant dateValue = item->data(0, Qt::UserRole);
                const QString id = item->data(0, Qt::UserRole + 1).toString();
                if (!dateValue.isValid() || id.isEmpty())
                    return;
                openTaskDetail(dateValue.toDate(), id, &dialog);
            });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void SummaryPanel::addEditDeleteButtons(QTreeWidget *tree, QHBoxLayout *layout, QWidget *parent)
{
    auto *editButton = new QPushButton(QStringLiteral("编辑"), parent);
    auto *deleteButton = new QPushButton(QStringLiteral("删除"), parent);
    for (QPushButton *button : {editButton, deleteButton}) {
        button->setProperty("role", QStringLiteral("mini"));
        button->setCursor(Qt::PointingHandCursor);
    }
    editButton->setToolTip(QStringLiteral("修改选中工作的内容"));
    deleteButton->setToolTip(QStringLiteral("删除选中的工作（含其跟踪记录）"));

    connect(editButton, &QPushButton::clicked, this, [this, tree, parent]() {
        const auto selected = resolveTask(tree);
        if (selected.second.isEmpty())
            return;

        QString current;
        for (const WorkTask &task : m_store->record(selected.first).tasks) {
            if (task.id == selected.second) {
                current = task.text;
                break;
            }
        }

        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(
            parent, QStringLiteral("编辑工作任务"), QStringLiteral("任务内容："), current, &ok);
        if (!ok || text.trimmed().isEmpty())
            return;
        m_store->updateTask(selected.first, selected.second, text.trimmed());
    });

    connect(deleteButton, &QPushButton::clicked, this, [this, tree, parent]() {
        const auto selected = resolveTask(tree);
        if (selected.second.isEmpty())
            return;

        const auto answer = QMessageBox::question(
            parent, QStringLiteral("删除工作任务"),
            QStringLiteral("删除后该工作的跟踪记录也会一并删除，确定吗？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
        m_store->removeTask(selected.first, selected.second);
    });

    layout->addWidget(editButton);
    layout->addWidget(deleteButton);
}
