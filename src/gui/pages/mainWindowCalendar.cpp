#include "mainWindowCalendar.h"

#include <QAbstractItemView>
#include <QCalendarWidget>
#include <QColor>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTime>
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>
#include <ctime>
#include <memory>
#include <string>
#include <utility>

#include "chessClub.h"
#include "mainWindowUiHelpers.h"
#include "mainWindow.h"
#include "match.h"
#include "player.h"
#include "scheduleValidator.h"

namespace {

using main_window_ui::configureFixedTable;
using main_window_ui::makeCenteredTableItem;
using main_window_ui::makeManaged;
using main_window_ui::makeOwned;
using main_window_ui::makeTableItem;

constexpr int CALENDAR_START_HOUR = 0;
constexpr int CALENDAR_END_HOUR = 23;
constexpr int CALENDAR_CELL_HEIGHT = 32;
constexpr int CALENDAR_SQUARE_SPACING = 3;

enum class EventCategoryCode {
    CAT_ALL = 0,
    CAT_TOURNAMENT_PLAYED = 1,
    CAT_TOURNAMENT_UNPLAYED = 2,
    CAT_STANDALONE_UNPLAYED = 3,
    CAT_STANDALONE_PLAYED = 4
};

struct CalEvent {
    EventCategoryCode kind = EventCategoryCode::CAT_TOURNAMENT_UNPLAYED;
    int id = -1;
    QDate date;
    QTime startTime;
    QTime endTime;
    QString title;
    QString subtitle;
    QVector<int> memberIds;
};

struct CalendarFilter {
    EventCategoryCode kind = EventCategoryCode::CAT_ALL;
    int memberId = -1;
};

EventCategoryCode resolveEventCategory(const Match &match)
{
    const bool isTourneyMatch = (match.getTournamentId() > 0);
    const bool isPlayed = match.getResult().isPlayed();

    if (isTourneyMatch) {
        return isPlayed ? EventCategoryCode::CAT_TOURNAMENT_PLAYED : EventCategoryCode::CAT_TOURNAMENT_UNPLAYED;
    }
    return isPlayed ? EventCategoryCode::CAT_STANDALONE_PLAYED : EventCategoryCode::CAT_STANDALONE_UNPLAYED;
}

QString categoryLabelText(EventCategoryCode categoryCode)
{
    switch (categoryCode) {
    case EventCategoryCode::CAT_TOURNAMENT_PLAYED:
        return QStringLiteral("Партия в турнире - сыграна");
    case EventCategoryCode::CAT_TOURNAMENT_UNPLAYED:
        return QStringLiteral("Партия в турнире - не сыграна");
    case EventCategoryCode::CAT_STANDALONE_UNPLAYED:
        return QStringLiteral("Партия вне турнира - не сыграна");
    case EventCategoryCode::CAT_STANDALONE_PLAYED:
        return QStringLiteral("Партия вне турнира - сыграна");
    default:
        return QStringLiteral("Все события");
    }
}

void categoryPalette(EventCategoryCode categoryCode, QString &bg, QString &border)
{
    switch (categoryCode) {
    case EventCategoryCode::CAT_TOURNAMENT_PLAYED:
        bg = QStringLiteral("#478f63");
        border = QStringLiteral("#77c494");
        break;
    case EventCategoryCode::CAT_TOURNAMENT_UNPLAYED:
        bg = QStringLiteral("#8f6791");
        border = QStringLiteral("#c99ecc");
        break;
    case EventCategoryCode::CAT_STANDALONE_UNPLAYED:
        bg = QStringLiteral("#b88435");
        border = QStringLiteral("#ebb860");
        break;
    case EventCategoryCode::CAT_STANDALONE_PLAYED:
    default:
        bg = QStringLiteral("#c94a5a");
        border = QStringLiteral("#f27988");
        break;
    }
}

void categoryBadgeColors(EventCategoryCode categoryCode, QColor &cellBg, QColor &textColor)
{
    switch (categoryCode) {
    case EventCategoryCode::CAT_TOURNAMENT_PLAYED:
        cellBg = QColor(QStringLiteral("#2c4a39"));
        textColor = QColor(QStringLiteral("#a8f0c3"));
        break;
    case EventCategoryCode::CAT_TOURNAMENT_UNPLAYED:
        cellBg = QColor(QStringLiteral("#4d374e"));
        textColor = QColor(QStringLiteral("#f2c9f5"));
        break;
    case EventCategoryCode::CAT_STANDALONE_UNPLAYED:
        cellBg = QColor(QStringLiteral("#544024"));
        textColor = QColor(QStringLiteral("#ffe0a3"));
        break;
    case EventCategoryCode::CAT_STANDALONE_PLAYED:
    default:
        cellBg = QColor(QStringLiteral("#5c2730"));
        textColor = QColor(QStringLiteral("#ffc4cc"));
        break;
    }
}

bool matchToCalEvent(
    const std::shared_ptr<Match> &match,
    const chessClub &club,
    const QDate &weekStart,
    const QDate &weekEnd,
    const QMap<int, Tournament::TimeControl> &standaloneMatchControls,
    CalEvent &outEvent)
{
    if (!match || match->isArchived() || !match->getWhitePlayer() || !match->getBlackPlayer()) {
        return false;
    }

    std::time_t startEpoch = 0;
    QDate d;
    QTime st;
    if (!ScheduleValidator::parseDateTimeString(match->getDate().toString(), startEpoch, d, st)
        || d < weekStart || d > weekEnd) {
        return false;
    }

    Tournament::TimeControl ctrl = Tournament::TimeControl::Rapid;
    const bool isTourneyMatch = (match->getTournamentId() > 0);
    if (isTourneyMatch) {
        if (auto t = club.findEventById(match->getTournamentId())) {
            ctrl = t->getTimeControl();
        }
    } else if (standaloneMatchControls.contains(match->getId())) {
        ctrl = standaloneMatchControls.value(match->getId());
    }

    const int durMin = ScheduleValidator::estimatedMatchDurationMin(ctrl);
    outEvent.kind = resolveEventCategory(*match);
    outEvent.id = match->getId();
    outEvent.date = d;
    outEvent.startTime = st;
    outEvent.endTime = st.addSecs(durMin * 60);
    outEvent.title = isTourneyMatch
        ? QStringLiteral("Турнир #%1 · Партия #%2").arg(match->getTournamentId()).arg(match->getId())
        : QStringLiteral("Партия #%1").arg(match->getId());
    outEvent.subtitle = QStringLiteral("%1 — %2")
        .arg(QString::fromStdString(match->getWhitePlayer()->getFullName()),
             QString::fromStdString(match->getBlackPlayer()->getFullName()));
    outEvent.memberIds = {match->getWhitePlayer()->getId(), match->getBlackPlayer()->getId()};
    return true;
}

QVector<CalEvent> collectWeekEvents(
    const chessClub &club,
    const QDate &weekStart,
    const QDate &weekEnd,
    const QMap<int, Tournament::TimeControl> &standaloneMatchControls)
{
    QVector<CalEvent> events;

    for (const auto &match : club.getMatches()) {
        CalEvent ev;
        if (matchToCalEvent(match, club, weekStart, weekEnd, standaloneMatchControls, ev)) {
            events.push_back(std::move(ev));
        }
    }

    return events;
}

QVector<CalEvent> collectSlotEvents(
    const QVector<CalEvent> &events,
    const QDate &dayDate,
    int hour,
    const CalendarFilter &filter)
{
    QVector<CalEvent> slotEvents;
    for (const auto &ev : events) {
        const bool matchesSlot = (ev.date == dayDate)
            && (ev.startTime.hour() == hour)
            && (filter.kind == EventCategoryCode::CAT_ALL || ev.kind == filter.kind)
            && (filter.memberId <= 0 || ev.memberIds.contains(filter.memberId));
        if (matchesSlot) {
            slotEvents.push_back(ev);
        }
    }
    return slotEvents;
}

void showSlotEventsDialog(
    QWidget *parent,
    const QDate &dayDate,
    int hour,
    const QVector<CalEvent> &slotEvents)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(
        QStringLiteral("События · %1 · %2:00")
            .arg(dayDate.toString(QStringLiteral("dd.MM.yyyy")))
            .arg(hour, 2, 10, QChar('0')));
    dialog.resize(860, 440);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *headerLbl = makeOwned<QLabel>(
        &dialog,
        QStringLiteral("<b>%1</b>, %2:00 — всего событий в слоте: <b>%3</b>")
            .arg(dayDate.toString(QStringLiteral("dd.MM.yyyy")))
            .arg(hour, 2, 10, QChar('0'))
            .arg(slotEvents.size()));
    layout->addWidget(headerLbl);

    auto *table = makeOwned<QTableWidget>(&dialog);
    table->setColumnCount(4);
    table->setHorizontalHeaderLabels({
        QStringLiteral("Время"),
        QStringLiteral("Событие"),
        QStringLiteral("Участники"),
        QStringLiteral("Категория")
    });
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->setVisible(false);
    table->setRowCount(static_cast<int>(slotEvents.size()));

    for (int i = 0; i < static_cast<int>(slotEvents.size()); ++i) {
        const auto &ev = slotEvents[i];
        const QString timeRange = QStringLiteral("%1–%2")
            .arg(ev.startTime.toString(QStringLiteral("HH:mm")),
                 ev.endTime.toString(QStringLiteral("HH:mm")));
        auto *catItem = makeTableItem(categoryLabelText(ev.kind));
        QColor catBg;
        QColor catFg;
        categoryBadgeColors(ev.kind, catBg, catFg);
        catItem->setBackground(catBg);
        catItem->setForeground(catFg);

        table->setItem(i, 0, makeCenteredTableItem(timeRange));
        table->setItem(i, 1, makeTableItem(ev.title));
        table->setItem(i, 2, makeTableItem(ev.subtitle));
        table->setItem(i, 3, catItem);
    }

    configureFixedTable(table, {110, 185, 295, 230});
    layout->addWidget(table, 1);

    auto *bottomRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    bottomRow->addStretch();
    bottomRow->addWidget(closeBtn);
    layout->addLayout(bottomRow);
    QObject::connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

QPushButton *makeViewEventsButton(
    QWidget *slotCell,
    const QDate &dayDate,
    int hour,
    const QVector<CalEvent> &slotEvents)
{
    auto *btn = makeOwned<QPushButton>(
        slotCell,
        QStringLiteral("Посмотреть события (%1)").arg(slotEvents.size()));
    btn->setToolTip(QStringLiteral("Открыть список всех событий (%1) за %2 %3:00")
                        .arg(slotEvents.size())
                        .arg(dayDate.toString(QStringLiteral("dd.MM.yyyy")))
                        .arg(hour, 2, 10, QChar('0')));
    btn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: #464a5e; color: #f2f1f7; border: 1px solid #6b718f; "
        "border-radius: 4px; padding: 1px 8px; min-height: 18px; font-size: 10px; font-weight: 600; }"
        "QPushButton:hover { background-color: #565b73; border-color: #9ba3bd; }"));

    QObject::connect(btn, &QPushButton::clicked, slotCell, [slotCell, dayDate, hour, slotEvents]() {
        showSlotEventsDialog(slotCell->window(), dayDate, hour, slotEvents);
    });
    return btn;
}

void syncMemberCombo(QComboBox *memberCombo, const chessClub &club)
{
    if (!memberCombo) {
        return;
    }

    const int prevMember = memberCombo->currentData().toInt();
    const QSignalBlocker blocker(memberCombo);
    memberCombo->clear();
    memberCombo->addItem(QStringLiteral("Все участники"), -1);
    for (const auto &m : club.getPlayers()) {
        if (m && !m->isArchived()) {
            memberCombo->addItem(
                QStringLiteral("ID %1 · %2").arg(m->getId()).arg(QString::fromStdString(m->getFullName())),
                m->getId());
        }
    }
    const int idx = memberCombo->findData(prevMember);
    memberCombo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void populateGridHeaders(QGridLayout *grid, QWidget *gridContainer, const QDate &weekStart)
{
    auto *corner = makeOwned<QLabel>(gridContainer, QStringLiteral("Время"));
    corner->setFixedWidth(52);
    corner->setAlignment(Qt::AlignCenter);
    corner->setStyleSheet(QStringLiteral("font-size: 11px; font-weight: 700; color: #b8b5c8; padding: 2px;"));
    grid->addWidget(corner, 0, 0);

    const QStringList dayNames = {
        QStringLiteral("Пн"), QStringLiteral("Вт"), QStringLiteral("Ср"),
        QStringLiteral("Чт"), QStringLiteral("Пт"), QStringLiteral("Сб"), QStringLiteral("Вс")
    };
    const QDate today = QDate::currentDate();

    for (int col = 0; col < 7; ++col) {
        const QDate dayDate = weekStart.addDays(col);
        const bool isToday = (dayDate == today);
        auto *dayHdr = makeOwned<QLabel>(gridContainer,
            QStringLiteral("%1 %2").arg(dayNames[col], dayDate.toString(QStringLiteral("dd.MM"))));
        dayHdr->setAlignment(Qt::AlignCenter);
        dayHdr->setMinimumWidth(110);
        dayHdr->setStyleSheet(isToday
            ? QStringLiteral("background-color: #744f76; color: #ffffff; font-size: 11px; font-weight: 700; border-radius: 5px; padding: 3px;")
            : QStringLiteral("background-color: #454858; color: #f2f1f7; font-size: 11px; font-weight: 600; border-radius: 5px; padding: 3px;"));
        grid->addWidget(dayHdr, 0, col + 1);
    }
}

QWidget *buildSlotCell(
    QWidget *gridContainer,
    const QDate &dayDate,
    int hour,
    const QVector<CalEvent> &events,
    const CalendarFilter &filter)
{
    auto *slotCell = makeOwned<QWidget>(gridContainer);
    slotCell->setMinimumSize(110, CALENDAR_CELL_HEIGHT);
    slotCell->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    slotCell->setStyleSheet(QStringLiteral(
        "QWidget#calSlotCell { background-color: #353846; border: 1px solid #484c5e; border-radius: 5px; }"));
    slotCell->setObjectName(QStringLiteral("calSlotCell"));

    auto *cellLayout = makeOwned<QHBoxLayout>(slotCell);
    cellLayout->setContentsMargins(5, 3, 5, 3);
    cellLayout->setSpacing(CALENDAR_SQUARE_SPACING);
    cellLayout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    if (const QVector<CalEvent> slotEvents = collectSlotEvents(events, dayDate, hour, filter); !slotEvents.isEmpty()) {
        cellLayout->addWidget(makeViewEventsButton(slotCell, dayDate, hour, slotEvents));
    }

    cellLayout->addStretch();
    return slotCell;
}

QWidget *buildCalendarGrid(
    const QDate &weekStart,
    const QVector<CalEvent> &events,
    const CalendarFilter &filter)
{
    constexpr int numHours = CALENDAR_END_HOUR - CALENDAR_START_HOUR + 1;

    auto *gridContainer = makeManaged<QWidget>();
    auto *grid = makeOwned<QGridLayout>(gridContainer);
    grid->setSpacing(3);
    grid->setContentsMargins(2, 2, 2, 2);

    for (int h = 0; h < numHours; ++h) {
        grid->setRowMinimumHeight(h + 1, CALENDAR_CELL_HEIGHT);
        grid->setRowStretch(h + 1, 1);
    }
    for (int c = 0; c < 7; ++c) {
        grid->setColumnStretch(c + 1, 1);
    }

    populateGridHeaders(grid, gridContainer, weekStart);

    for (int h = CALENDAR_START_HOUR; h <= CALENDAR_END_HOUR; ++h) {
        const int rowIdx = h - CALENDAR_START_HOUR + 1;
        auto *timeLbl = makeOwned<QLabel>(gridContainer, QStringLiteral("%1:00").arg(h, 2, 10, QChar('0')));
        timeLbl->setFixedWidth(52);
        timeLbl->setAlignment(Qt::AlignVCenter | Qt::AlignHCenter);
        timeLbl->setStyleSheet(QStringLiteral("font-size: 11px; color: #b8b5c8; font-weight: 600;"));
        grid->addWidget(timeLbl, rowIdx, 0);

        for (int col = 0; col < 7; ++col) {
            const QDate dayDate = weekStart.addDays(col);
            grid->addWidget(buildSlotCell(gridContainer, dayDate, h, events, filter), rowIdx, col + 1);
        }
    }

    return gridContainer;
}

} // namespace

namespace main_window_calendar {

QDate mondayOfWeek(const QDate &d)
{
    if (!d.isValid()) {
        return QDate::currentDate().addDays(-(QDate::currentDate().dayOfWeek() - 1));
    }
    return d.addDays(-(d.dayOfWeek() - 1));
}

QWidget *buildCalendarTab(
    MainWindow &window,
    QDate &weekStart,
    QScrollArea *&calendarScroll)
{
    auto *page = makeManaged<QWidget>();
    auto *rootLayout = makeOwned<QVBoxLayout>(page);
    rootLayout->setSpacing(6);
    rootLayout->setContentsMargins(6, 6, 6, 6);

    auto *topBar = makeManaged<QHBoxLayout>();
    topBar->setSpacing(6);

    auto *prevWeekBtn = makeOwned<QPushButton>(page, QStringLiteral("◀ Неделя"));
    auto *todayBtn = makeOwned<QPushButton>(page, QStringLiteral("Сегодня"));
    auto *nextWeekBtn = makeOwned<QPushButton>(page, QStringLiteral("Неделя ▶"));

    for (auto *btn : {prevWeekBtn, todayBtn, nextWeekBtn}) {
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { padding: 5px 10px; min-height: 16px; border-radius: 8px; font-size: 12px; }"));
    }

    auto *weekTitleLabel = makeOwned<QLabel>(page);
    weekTitleLabel->setObjectName(QStringLiteral("calendarWeekTitleLabel"));
    weekTitleLabel->setStyleSheet(QStringLiteral("font-size: 13px; font-weight: 700; padding: 0 6px;"));

    auto *kindCombo = makeOwned<QComboBox>(page);
    kindCombo->setObjectName(QStringLiteral("calendarKindCombo"));
    kindCombo->addItem(QStringLiteral("Все события"), static_cast<int>(EventCategoryCode::CAT_ALL));
    kindCombo->addItem(categoryLabelText(EventCategoryCode::CAT_TOURNAMENT_PLAYED), static_cast<int>(EventCategoryCode::CAT_TOURNAMENT_PLAYED));
    kindCombo->addItem(categoryLabelText(EventCategoryCode::CAT_TOURNAMENT_UNPLAYED), static_cast<int>(EventCategoryCode::CAT_TOURNAMENT_UNPLAYED));
    kindCombo->addItem(categoryLabelText(EventCategoryCode::CAT_STANDALONE_UNPLAYED), static_cast<int>(EventCategoryCode::CAT_STANDALONE_UNPLAYED));
    kindCombo->addItem(categoryLabelText(EventCategoryCode::CAT_STANDALONE_PLAYED), static_cast<int>(EventCategoryCode::CAT_STANDALONE_PLAYED));
    kindCombo->setStyleSheet(QStringLiteral("padding: 3px 8px; min-height: 22px; font-size: 12px;"));

    auto *memberCombo = makeOwned<QComboBox>(page);
    memberCombo->setObjectName(QStringLiteral("calendarMemberCombo"));
    memberCombo->addItem(QStringLiteral("Все участники"), -1);
    memberCombo->setMinimumWidth(190);
    memberCombo->setStyleSheet(QStringLiteral("padding: 3px 8px; min-height: 22px; font-size: 12px;"));

    auto *jumpDateEdit = makeOwned<QDateEdit>(page, QDate::currentDate());
    jumpDateEdit->setObjectName(QStringLiteral("calendarJumpDateEdit"));
    jumpDateEdit->setCalendarPopup(true);
    jumpDateEdit->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));
    jumpDateEdit->setStyleSheet(QStringLiteral("padding: 3px 8px; min-height: 22px; font-size: 12px;"));
    if (auto *cal = jumpDateEdit->calendarWidget()) {
        cal->setMaximumSize(300, 220);
        cal->setGridVisible(true);
    }

    auto *jumpLbl = makeOwned<QLabel>(page, QStringLiteral("Перейти:"));
    jumpLbl->setStyleSheet(QStringLiteral("font-size: 12px;"));

    topBar->addWidget(prevWeekBtn);
    topBar->addWidget(todayBtn);
    topBar->addWidget(nextWeekBtn);
    topBar->addWidget(weekTitleLabel);
    topBar->addStretch();
    topBar->addWidget(jumpLbl);
    topBar->addWidget(jumpDateEdit);
    topBar->addWidget(kindCombo);
    topBar->addWidget(memberCombo);
    rootLayout->addLayout(topBar);

    auto *legendBar = makeManaged<QHBoxLayout>();
    legendBar->setSpacing(10);
    legendBar->setContentsMargins(2, 0, 2, 0);

    auto addLegendItem = [page, legendBar](EventCategoryCode categoryCode) {
        QString bg;
        QString border;
        categoryPalette(categoryCode, bg, border);

        auto *swatch = makeOwned<QWidget>(page);
        swatch->setFixedSize(12, 12);
        swatch->setStyleSheet(QStringLiteral(
            "background-color: %1; border: 1px solid %2; border-radius: 3px;")
            .arg(bg, border));
        auto *lbl = makeOwned<QLabel>(page, categoryLabelText(categoryCode));
        lbl->setStyleSheet(QStringLiteral("font-size: 11px; color: #d5d2e3;"));
        legendBar->addWidget(swatch);
        legendBar->addWidget(lbl);
    };

    addLegendItem(EventCategoryCode::CAT_TOURNAMENT_PLAYED);
    addLegendItem(EventCategoryCode::CAT_TOURNAMENT_UNPLAYED);
    addLegendItem(EventCategoryCode::CAT_STANDALONE_UNPLAYED);
    addLegendItem(EventCategoryCode::CAT_STANDALONE_PLAYED);
    legendBar->addStretch();
    rootLayout->addLayout(legendBar);

    calendarScroll = makeOwned<QScrollArea>(page);
    calendarScroll->setWidgetResizable(true);
    calendarScroll->setFrameShape(QFrame::NoFrame);
    calendarScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    calendarScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    rootLayout->addWidget(calendarScroll, 1);

    QObject::connect(prevWeekBtn, &QPushButton::clicked, &window, [&window, &weekStart, jumpDateEdit]() {
        weekStart = weekStart.addDays(-7);
        const QSignalBlocker blocker(jumpDateEdit);
        jumpDateEdit->setDate(weekStart);
        window.refreshAll();
    });
    QObject::connect(todayBtn, &QPushButton::clicked, &window, [&window, &weekStart, jumpDateEdit]() {
        const QDate today = QDate::currentDate();
        weekStart = mondayOfWeek(today);
        const QSignalBlocker blocker(jumpDateEdit);
        jumpDateEdit->setDate(today);
        window.refreshAll();
    });
    QObject::connect(nextWeekBtn, &QPushButton::clicked, &window, [&window, &weekStart, jumpDateEdit]() {
        weekStart = weekStart.addDays(7);
        const QSignalBlocker blocker(jumpDateEdit);
        jumpDateEdit->setDate(weekStart);
        window.refreshAll();
    });
    QObject::connect(jumpDateEdit, &QDateEdit::dateChanged, &window, [&window, &weekStart](const QDate &d) {
        weekStart = mondayOfWeek(d);
        window.refreshAll();
    });
    QObject::connect(kindCombo, &QComboBox::currentIndexChanged, &window, [&window](int) {
        window.refreshAll();
    });
    QObject::connect(memberCombo, &QComboBox::currentIndexChanged, &window, [&window](int) {
        window.refreshAll();
    });

    return page;
}

void refreshCalendar(
    [[maybe_unused]] const MainWindow &window,
    const chessClub *club,
    QScrollArea *calendarScroll,
    const QWidget *calendarPage,
    QDate &weekStart,
    const QMap<int, Tournament::TimeControl> &standaloneMatchControls)
{
    if (!calendarScroll || !club) {
        return;
    }

    auto *memberCombo = calendarPage ? calendarPage->findChild<QComboBox *>(QStringLiteral("calendarMemberCombo")) : nullptr;
    const auto *kindCombo = calendarPage ? calendarPage->findChild<QComboBox *>(QStringLiteral("calendarKindCombo")) : nullptr;
    auto *weekTitleLabel = calendarPage ? calendarPage->findChild<QLabel *>(QStringLiteral("calendarWeekTitleLabel")) : nullptr;

    syncMemberCombo(memberCombo, *club);

    const QDate resolvedWeekStart = mondayOfWeek(weekStart.isValid() ? weekStart : QDate::currentDate());
    weekStart = resolvedWeekStart;
    const QDate weekEnd = resolvedWeekStart.addDays(6);

    if (weekTitleLabel) {
        weekTitleLabel->setText(QStringLiteral("%1 — %2")
                                  .arg(resolvedWeekStart.toString(QStringLiteral("dd.MM.yyyy")),
                                       weekEnd.toString(QStringLiteral("dd.MM.yyyy"))));
    }

    const CalendarFilter filter{
        kindCombo ? static_cast<EventCategoryCode>(kindCombo->currentData().toInt()) : EventCategoryCode::CAT_ALL,
        memberCombo ? memberCombo->currentData().toInt() : -1
    };
    const QVector<CalEvent> events = collectWeekEvents(
        *club, resolvedWeekStart, weekEnd, standaloneMatchControls);

    calendarScroll->setWidget(buildCalendarGrid(resolvedWeekStart, events, filter));
}

} // namespace main_window_calendar
