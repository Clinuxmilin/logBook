#include "mainwindow.h"

#include "calendargridwidget.h"
#include "datastore.h"
#include "daydetailpanel.h"
#include "holidayservice.h"
#include "summarypanel.h"

#include <QCloseEvent>
#include <QDate>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    m_store = new DataStore(this);
    m_store->load();
    m_holidays = new HolidayService(this);

    buildUi();
    applyStyle();

    m_today = QDate::currentDate();
    showMonth(m_today.year(), m_today.month());
    m_calendar->setSelectedDate(m_today);
    m_detail->setDate(m_today);
    updateHolidayStatus();

    m_holidays->ensureYear(m_today.year());
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    setWindowTitle(QStringLiteral("LogBook 工作日志"));
    const QRect available = screen() ? screen()->availableGeometry() : QRect(0, 0, 1280, 800);
    // 预留标题栏/边框高度，避免 125% 缩放下窗口超出屏幕
    resize(qMin(1180, available.width() - 40), qMin(900, available.height() - 120));
    setMinimumSize(qMin(1000, available.width() - 20), qMin(700, available.height() - 20));

    auto *root = new QWidget(this);
    root->setObjectName(QStringLiteral("root"));
    auto *rootLayout = new QVBoxLayout(root);
    rootLayout->setContentsMargins(12, 12, 12, 12);
    rootLayout->setSpacing(10);

    // 顶部：年月切换居中，左侧回到今天，右侧状态与同步
    auto *header = new QFrame(root);
    header->setObjectName(QStringLiteral("headerBar"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(16, 10, 16, 10);
    headerLayout->setSpacing(8);

    auto *todayButton = new QPushButton(QStringLiteral("回到今天"), header);
    todayButton->setProperty("role", QStringLiteral("primary"));
    todayButton->setCursor(Qt::PointingHandCursor);
    todayButton->setFixedSize(96, 34);

    const auto makeArrowButton = [header](const QString &text, const QString &tip) {
        auto *button = new QPushButton(text, header);
        button->setProperty("role", QStringLiteral("navArrow"));
        button->setToolTip(tip);
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedWidth(38);
        return button;
    };

    auto *prevYear = makeArrowButton(QStringLiteral("«"), QStringLiteral("切换到上一年"));
    auto *prevMonth = makeArrowButton(QStringLiteral("‹"), QStringLiteral("切换到上个月"));
    auto *nextMonth = makeArrowButton(QStringLiteral("›"), QStringLiteral("切换到下个月"));
    auto *nextYear = makeArrowButton(QStringLiteral("»"), QStringLiteral("切换到下一年"));

    m_monthLabel = new QLabel(header);
    m_monthLabel->setObjectName(QStringLiteral("monthLabel"));
    m_monthLabel->setAlignment(Qt::AlignCenter);
    m_monthLabel->setMinimumWidth(170);

    m_holidayStatus = new QLabel(header);
    m_holidayStatus->setObjectName(QStringLiteral("holidayStatus"));

    auto *leftBox = new QWidget(header);
    auto *leftLayout = new QHBoxLayout(leftBox);
    leftLayout->setContentsMargins(0, 0, 0, 0);

    auto *navBox = new QWidget(header);
    auto *navLayout = new QHBoxLayout(navBox);
    navLayout->setContentsMargins(0, 0, 0, 0);
    navLayout->setSpacing(6);
    navLayout->addWidget(prevYear);
    navLayout->addWidget(prevMonth);
    navLayout->addWidget(m_monthLabel);
    navLayout->addWidget(nextMonth);
    navLayout->addWidget(nextYear);
    navLayout->addSpacing(6);
    navLayout->addWidget(todayButton);

    auto *rightBox = new QWidget(header);
    auto *rightLayout = new QHBoxLayout(rightBox);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(8);
    rightLayout->addStretch();
    rightLayout->addWidget(m_holidayStatus);

    leftBox->setFixedWidth(280);
    rightBox->setFixedWidth(280);
    headerLayout->addWidget(leftBox);
    headerLayout->addStretch(1);
    headerLayout->addWidget(navBox);
    headerLayout->addStretch(1);
    headerLayout->addWidget(rightBox);

    // 主体：白色卡片内为日历 + 当日详情，下方为独立的月度汇总卡片
    auto *content = new QWidget(root);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(10);

    auto *calendarCard = new QFrame(content);
    calendarCard->setObjectName(QStringLiteral("card"));
    auto *calendarLayout = new QVBoxLayout(calendarCard);
    calendarLayout->setContentsMargins(12, 12, 12, 12);
    calendarLayout->setSpacing(8);

    m_calendar = new CalendarGridWidget(m_store, m_holidays, calendarCard);
    calendarLayout->addWidget(m_calendar, 0, Qt::AlignHCenter);

    auto *hDivider = new QFrame(calendarCard);
    hDivider->setObjectName(QStringLiteral("hDivider"));
    hDivider->setFixedHeight(1);
    calendarLayout->addWidget(hDivider);

    m_detail = new DayDetailPanel(m_store, m_holidays, calendarCard);
    m_detail->setFixedHeight(56);
    calendarLayout->addWidget(m_detail);

    // 月度汇总：独立卡片
    auto *summaryCard = new QFrame(content);
    summaryCard->setObjectName(QStringLiteral("summaryCard"));
    summaryCard->setMinimumHeight(160);
    auto *summaryLayout = new QVBoxLayout(summaryCard);
    summaryLayout->setContentsMargins(0, 0, 0, 0);
    m_summary = new SummaryPanel(m_store, m_holidays, summaryCard);
    summaryLayout->addWidget(m_summary);

    contentLayout->addWidget(calendarCard, 0, Qt::AlignHCenter);
    contentLayout->addWidget(summaryCard, 1);

    rootLayout->addWidget(header);
    rootLayout->addWidget(content, 1);

    setCentralWidget(root);

    connect(prevMonth, &QPushButton::clicked, this, [this]() { shiftMonth(-1); });
    connect(nextMonth, &QPushButton::clicked, this, [this]() { shiftMonth(1); });
    connect(prevYear, &QPushButton::clicked, this, [this]() { shiftYear(-1); });
    connect(nextYear, &QPushButton::clicked, this, [this]() { shiftYear(1); });
    connect(todayButton, &QPushButton::clicked, this, &MainWindow::goToToday);

    connect(m_calendar, &CalendarGridWidget::dateClicked,
            this, &MainWindow::onDateClicked);
    connect(m_summary, &SummaryPanel::dateActivated, this,
            [this](const QDate &date) { selectDate(date); });

    connect(m_store, &DataStore::dayChanged, this, [this](const QDate &) {
        m_calendar->refresh();
        m_summary->refresh();
        m_detail->refresh();
    });

    connect(m_holidays, &HolidayService::updated, this, [this]() {
        m_calendar->refresh();
        m_summary->refresh();
        m_detail->refreshHolidayInfo();
    });
    connect(m_holidays, &HolidayService::statusChanged,
            this, &MainWindow::updateHolidayStatus);
}

void MainWindow::showMonth(int year, int month)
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

    m_calendar->setMonth(year, month);
    m_summary->setMonth(year, month);
    m_monthLabel->setText(QStringLiteral("%1年%2月").arg(year).arg(month));
    m_holidays->ensureYear(year);
    // 日历首尾会显示上/下月日期，跨年时也要取到相邻年份的节假日
    if (month == 12)
        m_holidays->ensureYear(year + 1);
    else if (month == 1)
        m_holidays->ensureYear(year - 1);
}

void MainWindow::shiftMonth(int delta)
{
    const QDate firstDay(m_year, m_month, 1);
    const QDate target = firstDay.addMonths(delta);
    showMonth(target.year(), target.month());
}

void MainWindow::shiftYear(int delta)
{
    showMonth(m_year + delta, m_month);
}

void MainWindow::goToToday()
{
    const QDate today = QDate::currentDate();
    showMonth(today.year(), today.month());
    m_calendar->setSelectedDate(today);
    m_detail->setDate(today);
}

void MainWindow::onDateClicked(const QDate &date)
{
    selectDate(date);
}

void MainWindow::selectDate(const QDate &date)
{
    if (!date.isValid())
        return;

    if (date.year() != m_year || date.month() != m_month)
        showMonth(date.year(), date.month());

    m_calendar->setSelectedDate(date);
    m_detail->setDate(date);
}

void MainWindow::updateHolidayStatus()
{
    if (m_holidayStatus)
        m_holidayStatus->setText(m_holidays->statusText());
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_store)
        m_store->save();
    QMainWindow::closeEvent(event);
}

void MainWindow::applyStyle()
{
    setStyleSheet(QStringLiteral(R"(
QWidget#root {
    background-color: #e9edf4;
}
QWidget#headerBar {
    background: transparent;
    border: none;
}
QDialog#appDialog {
    background-color: #f3f5f9;
}
QFrame#card {
    background-color: #ffffff;
    border: 1px solid #e3e9f1;
    border-radius: 14px;
}
QFrame#summaryCard {
    background-color: #e9edf4;
    border: 1px solid #dbe1ea;
    border-radius: 14px;
}
QFrame#hDivider {
    background-color: #e6ebf2;
    border: none;
}
QScrollArea {
    background: transparent;
    border: none;
}
QLabel#monthLabel {
    font-size: 22px;
    font-weight: 700;
    color: #0f172a;
}
QLabel#holidayStatus {
    color: #566173;
    font-size: 12px;
}
QPushButton[role="nav"] {
    background-color: #f7f9fc;
    border: 1px solid #e1e8f2;
    border-radius: 8px;
    padding: 6px 12px;
    color: #334155;
}
QPushButton[role="nav"]:hover {
    background-color: #eef4ff;
    border-color: #bfdbfe;
}
QPushButton[role="nav"]:pressed {
    background-color: #e3edff;
}
QPushButton[role="navArrow"] {
    background-color: #f7f9fc;
    border: 1px solid #e1e8f2;
    border-radius: 8px;
    color: #334155;
    font-size: 17px;
    padding: 3px 0;
}
QPushButton[role="navArrow"]:hover {
    background-color: #eef4ff;
    border-color: #bfdbfe;
}
QPushButton[role="navArrow"]:pressed {
    background-color: #e3edff;
}
QPushButton[role="primary"] {
    background-color: #5b7cfa;
    color: #ffffff;
    border: none;
    border-radius: 8px;
    padding: 7px 18px;
    font-weight: 600;
}
QPushButton[role="primary"]:hover {
    background-color: #4a6beb;
}
QPushButton[role="ghost"] {
    background-color: transparent;
    color: #5b7cfa;
    border: 1px dashed #c7d2fe;
    border-radius: 8px;
    padding: 5px 12px;
}
QPushButton[role="ghost"]:hover {
    background-color: #f1f4ff;
    border-style: solid;
}
QPushButton[role="soft"] {
    background-color: #f7f9fc;
    border: 1px solid #dbe1ea;
    border-radius: 8px;
    padding: 6px 14px;
    color: #334155;
    font-size: 13px;
}
QPushButton[role="soft"]:hover {
    background-color: #eef4ff;
    border-color: #93c5fd;
}
QPushButton[role="mini"] {
    background-color: #f8fafc;
    border: 1px solid #e2e8f0;
    border-radius: 6px;
    padding: 3px 9px;
    color: #475569;
    font-size: 12px;
}
QPushButton[role="mini"]:hover {
    background-color: #eef4ff;
    border-color: #bfdbfe;
}
QComboBox#typeCombo {
    background-color: #f8fafc;
    border: 1px solid #e2e8f0;
    border-radius: 8px;
    padding: 5px 10px;
    color: #1e293b;
    font-size: 13px;
}
QComboBox#typeCombo:hover {
    border-color: #93c5fd;
    background-color: #f2f7ff;
}
QComboBox#typeCombo::drop-down {
    border: none;
    width: 24px;
}
QComboBox#typeCombo QAbstractItemView {
    background-color: #ffffff;
    border: 1px solid #e2e8f0;
    selection-background-color: #eef4ff;
    selection-color: #1e293b;
    outline: none;
}
QLabel#detailTitle {
    font-size: 17px;
    font-weight: 700;
    color: #0f172a;
}
QLabel#detailSubtitle {
    color: #566173;
    font-size: 12px;
}
QFrame#divider {
    background-color: #eef2f7;
    border: none;
}
QFrame#vDivider {
    background-color: #d9e0ea;
    border: none;
}
QFrame#summaryEmbedded {
    background-color: transparent;
    border: none;
}
QLabel#sectionLabel {
    color: #334155;
    font-size: 13px;
    font-weight: 600;
}
QLabel#hintLabel {
    color: #7c8698;
    font-size: 11px;
}
QTextEdit#noteEdit {
    background-color: #f7f9fc;
    border: 1px solid #dbe1ea;
    border-radius: 8px;
    padding: 6px;
    color: #1e293b;
    font-size: 13px;
}
QTextEdit#noteEdit:focus {
    border-color: #93c5fd;
}
QTreeWidget#taskTree {
    background-color: #f7f9fc;
    border: 1px solid #dbe1ea;
    border-radius: 8px;
    padding: 2px;
    color: #1e293b;
    font-size: 13px;
}
QTreeWidget#taskTree::item {
    padding: 3px 4px;
    border-radius: 4px;
}
QTreeWidget#taskTree::item:selected {
    background-color: #e8f0ff;
    color: #1e293b;
}
QTextBrowser#trackBrowser {
    background-color: #f7f9fc;
    border: 1px solid #dbe1ea;
    border-radius: 8px;
    padding: 6px;
}
QLabel#summaryTitle {
    font-size: 15px;
    font-weight: 700;
    color: #0f172a;
}
QLabel#summaryStats {
    font-size: 13px;
    color: #334155;
}
QLabel#weekHeader {
    color: #7d8494;
    font-size: 12px;
    padding: 0;
}
QLabel#weekHeader[weekend="true"] {
    color: #e57373;
}
QLabel#dayNum {
    font-size: 14px;
    font-weight: 600;
    color: #2b2f3a;
}
QLabel#daySub {
    font-size: 11px;
    color: #6f7787;
}
QLabel#dayDot {
    background-color: #6b7485;
    border-radius: 3px;
}
DayCell {
    background-color: #ffffff;
    border: 1px solid #edf0f5;
    border-radius: 10px;
}
DayCell[outMonth="true"] {
    background-color: #ffffff;
}
DayCell[holiday="true"] {
    background-color: #fff1f1;
    border-color: #f8dede;
}
DayCell[outMonth="true"][holiday="true"] {
    background-color: #fffafa;
}
DayCell[today="true"] {
    border-color: #c7d2fe;
}
DayCell[selected="true"] {
    background-color: #ffffff;
    border-color: #5b7cfa;
}
DayCell:hover {
    border-color: #c7d2fe;
}
DayCell[selected="true"]:hover {
    border-color: #5b7cfa;
}
DayCell[selected="true"] QLabel#dayNum {
    color: #5b7cfa;
}
DayCell[outMonth="true"] QLabel#dayNum,
DayCell[outMonth="true"] QLabel#daySub {
    color: #c9ced6;
}
)"));
}
