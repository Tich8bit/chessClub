#include "mainWindowCalendar.h"

#include <QCalendarWidget>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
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
#include "mainwindow.h"
#include "match.h"
#include "player.h"
#include "schedulevalidator.h"

namespace {

using main_window_ui::makeManaged;
using main_window_ui::makeOwned;

constexpr int CALENDAR_START_HOUR = 8;
constexpr int CALENDAR_END_HOUR = 21;
constexpr int CALENDAR_CELL_HEIGHT = 32;
constexpr int CALENDAR_SQUARE_SPACING = 3;

enum EventCategoryCode {
    CAT_ALL = 0,
    CAT_TOURNAMENT_PLAYED = 1,
    CAT_TOURNAMENT_UNPLAYED = 2,
    CAT_STANDALONE_UNPLAYED = 3,
    CAT_STANDALONE_PLAYED = 4
};

struct CalEvent {
    int kind = CAT_TOURNAMENT_UNPLAYED;
    int id = -1;
    QDate date;
    QTime startTime;
    QTime endTime;
    QString title;
    QString subtitle;
    QVector<int> memberIds;
};

struct CalendarFilter {
    int kind = CAT_ALL;
    int memberId = -1;
};

int resolveEventCategory(const Match &match)
{
    const bool isTourneyMatch = (match.getTournamentId() > 0);
    const bool isPlayed = match.getResult().isPlayed();

    if (isTourneyMatch) {
        return isPlayed ? CAT_TOURNAMENT_PLAYED : CAT_TOURNAMENT_UNPLAYED;
    }
    return isPlayed ? CAT_STANDALONE_PLAYED : CAT_STANDALONE_UNPLAYED;
}

QString categoryLabelText(int categoryCode)
{
    switch (categoryCode) {
    case CAT_TOURNAMENT_PLAYED:
        return QString("Партия в турнире - сыграна");
    case CAT_TOURNAMENT_UNPLAYED:
        return QString("Партия в турнире - не сыграна");
    case CAT_STANDALONE_UNPLAYED:
        return QString("Партия вне турнира - не сыграна");
    case CAT_STANDALONE_PLAYED:
        return QString("Партия вне турнира - сыграна");
    default:
        return QString("Все события");
    }
}

void categoryPalette(int categoryCode, QString &bg, QString &border)
{
    switch (categoryCode) {
    case CAT_TOURNAMENT_PLAYED:
        bg = "#478f63";
        border = "#77c494";
        break;
    case CAT_TOURNAMENT_UNPLAYED:
        bg = "#8f6791";
        border = "#c99ecc";
        break;
    case CAT_STANDALONE_UNPLAYED:
        bg = "#b88435";
        border = "#ebb860";
        break;
    case CAT_STANDALONE_PLAYED:
    default:
        bg = "#68708a";
        border = "#9ba3bd";
        break;
    }
}

QVector<CalEvent> collectWeekEvents(
    const chessClub &club,
    const QDate &weekStart,
    const QDate &weekEnd,
    const QMap<int, Tournament::TimeControl> &standaloneMatchControls)
{
    QVector<CalEvent> events;

    for (const auto &match : club.getMatches()) {
        if (!match || match->isArchived() || !match->getWhitePlayer() || !match->getBlackPlayer()) {
            continue;
        }
        std::time_t startEpoch = 0;
        QDate d;
        QTime st;
        if (!ScheduleValidator::parseDateTimeString(match->getDate().toString(), startEpoch, d, st)
            || d < weekStart || d > weekEnd) {
            continue;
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
        CalEvent ev;
        ev.kind = resolveEventCategory(*match);
        ev.id = match->getId();
        ev.date = d;
        ev.startTime = st;
        ev.endTime = st.addSecs(durMin * 60);
        ev.title = isTourneyMatch
            ? QString("Турнир #%1 · Партия #%2").arg(match->getTournamentId()).arg(match->getId())
            : QString("Партия #%1").arg(match->getId());
        ev.subtitle = QString("%1 — %2")
            .arg(QString::fromStdString(match->getWhitePlayer()->getFullName()),
                 QString::fromStdString(match->getBlackPlayer()->getFullName()));
        ev.memberIds = {match->getWhitePlayer()->getId(), match->getBlackPlayer()->getId()};
        events.push_back(std::move(ev));
    }

    return events;
}

QLabel *makeEventChip(QWidget *slotCell, const CalEvent &ev)
{
    constexpr int squareSize = 14;

    auto *chip = makeOwned<QLabel>(slotCell);
    chip->setFixedSize(squareSize, squareSize);
    chip->setText(QString());
    chip->setAttribute(Qt::WA_TransparentForMouseEvents, false);

    const QString kindLabel = categoryLabelText(ev.kind);

    chip->setToolTip(QString(
        "<b>%1</b> (%2–%3)<br>"
        "<b>Категория:</b> %4<br>"
        "%5")
        .arg(ev.title, ev.startTime.toString("HH:mm"), ev.endTime.toString("HH:mm"), kindLabel, ev.subtitle));

    QString bg;
    QString border;
    categoryPalette(ev.kind, bg, border);

    chip->setStyleSheet(QString(
        "QLabel { background-color: %1; border: 1px solid %2; "
        "border-radius: 3px; padding: 0px; margin: 0px; }"
        "QLabel:hover { border: 2px solid #eef1ea; }")
        .arg(bg, border));

    return chip;
}

void syncMemberCombo(QComboBox *memberCombo, const chessClub &club)
{
    if (!memberCombo) {
        return;
    }

    const int prevMember = memberCombo->currentData().toInt();
    const QSignalBlocker blocker(memberCombo);
    memberCombo->clear();
    memberCombo->addItem("Все участники", -1);
    for (const auto &m : club.getPlayers()) {
        if (m && !m->isArchived()) {
            memberCombo->addItem(
                QString("ID %1 · %2").arg(m->getId()).arg(QString::fromStdString(m->getFullName())),
                m->getId());
        }
    }
    const int idx = memberCombo->findData(prevMember);
    memberCombo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void populateGridHeaders(QGridLayout *grid, QWidget *gridContainer, const QDate &weekStart)
{
    auto *corner = makeOwned<QLabel>(gridContainer, "Время");
    corner->setFixedWidth(52);
    corner->setAlignment(Qt::AlignCenter);
    corner->setStyleSheet("font-size: 11px; font-weight: 700; color: #b8b5c8; padding: 2px;");
    grid->addWidget(corner, 0, 0);

    const QStringList dayNames = {"Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс"};
    const QDate today = QDate::currentDate();

    for (int col = 0; col < 7; ++col) {
        const QDate dayDate = weekStart.addDays(col);
        const bool isToday = (dayDate == today);
        auto *dayHdr = makeOwned<QLabel>(gridContainer,
            QString("%1 %2").arg(dayNames[col], dayDate.toString("dd.MM")));
        dayHdr->setAlignment(Qt::AlignCenter);
        dayHdr->setMinimumWidth(110);
        dayHdr->setStyleSheet(isToday
            ? "background-color: #744f76; color: #ffffff; font-size: 11px; font-weight: 700; border-radius: 5px; padding: 3px;"
            : "background-color: #454858; color: #f2f1f7; font-size: 11px; font-weight: 600; border-radius: 5px; padding: 3px;");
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
    slotCell->setStyleSheet(
        "QWidget#calSlotCell { background-color: #353846; border: 1px solid #484c5e; border-radius: 5px; }");
    slotCell->setObjectName("calSlotCell");

    auto *cellLayout = makeOwned<QHBoxLayout>(slotCell);
    cellLayout->setContentsMargins(5, 3, 5, 3);
    cellLayout->setSpacing(CALENDAR_SQUARE_SPACING);
    cellLayout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    for (const auto &ev : events) {
        const bool matchesSlot = (ev.date == dayDate)
            && (ev.startTime.hour() == hour)
            && (filter.kind == CAT_ALL || ev.kind == filter.kind)
            && (filter.memberId <= 0 || ev.memberIds.contains(filter.memberId));
        if (matchesSlot) {
            cellLayout->addWidget(makeEventChip(slotCell, ev));
        }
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
        auto *timeLbl = makeOwned<QLabel>(gridContainer, QString("%1:00").arg(h, 2, 10, QChar('0')));
        timeLbl->setFixedWidth(52);
        timeLbl->setAlignment(Qt::AlignVCenter | Qt::AlignHCenter);
        timeLbl->setStyleSheet("font-size: 11px; color: #b8b5c8; font-weight: 600;");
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

    auto *prevWeekBtn = makeOwned<QPushButton>(page, "◀ Неделя");
    auto *todayBtn = makeOwned<QPushButton>(page, "Сегодня");
    auto *nextWeekBtn = makeOwned<QPushButton>(page, "Неделя ▶");

    for (auto *btn : {prevWeekBtn, todayBtn, nextWeekBtn}) {
        btn->setStyleSheet(
            "QPushButton { padding: 5px 10px; min-height: 16px; border-radius: 8px; font-size: 12px; }");
    }

    auto *weekTitleLabel = makeOwned<QLabel>(page);
    weekTitleLabel->setObjectName("calendarWeekTitleLabel");
    weekTitleLabel->setStyleSheet("font-size: 13px; font-weight: 700; padding: 0 6px;");

    auto *kindCombo = makeOwned<QComboBox>(page);
    kindCombo->setObjectName("calendarKindCombo");
    kindCombo->addItem("Все события", CAT_ALL);
    kindCombo->addItem(categoryLabelText(CAT_TOURNAMENT_PLAYED), CAT_TOURNAMENT_PLAYED);
    kindCombo->addItem(categoryLabelText(CAT_TOURNAMENT_UNPLAYED), CAT_TOURNAMENT_UNPLAYED);
    kindCombo->addItem(categoryLabelText(CAT_STANDALONE_UNPLAYED), CAT_STANDALONE_UNPLAYED);
    kindCombo->addItem(categoryLabelText(CAT_STANDALONE_PLAYED), CAT_STANDALONE_PLAYED);
    kindCombo->setStyleSheet("padding: 3px 8px; min-height: 22px; font-size: 12px;");

    auto *memberCombo = makeOwned<QComboBox>(page);
    memberCombo->setObjectName("calendarMemberCombo");
    memberCombo->addItem("Все участники", -1);
    memberCombo->setMinimumWidth(190);
    memberCombo->setStyleSheet("padding: 3px 8px; min-height: 22px; font-size: 12px;");

    auto *jumpDateEdit = makeOwned<QDateEdit>(page, QDate::currentDate());
    jumpDateEdit->setObjectName("calendarJumpDateEdit");
    jumpDateEdit->setCalendarPopup(true);
    jumpDateEdit->setDisplayFormat("dd.MM.yyyy");
    jumpDateEdit->setStyleSheet("padding: 3px 8px; min-height: 22px; font-size: 12px;");
    if (auto *cal = jumpDateEdit->calendarWidget()) {
        cal->setMaximumSize(300, 220);
        cal->setGridVisible(true);
    }

    auto *jumpLbl = makeOwned<QLabel>(page, "Перейти:");
    jumpLbl->setStyleSheet("font-size: 12px;");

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

    auto addLegendItem = [page, legendBar](int categoryCode) {
        QString bg;
        QString border;
        categoryPalette(categoryCode, bg, border);

        auto *swatch = makeOwned<QWidget>(page);
        swatch->setFixedSize(12, 12);
        swatch->setStyleSheet(QString(
            "background-color: %1; border: 1px solid %2; border-radius: 3px;")
            .arg(bg, border));
        auto *lbl = makeOwned<QLabel>(page, categoryLabelText(categoryCode));
        lbl->setStyleSheet("font-size: 11px; color: #d5d2e3;");
        legendBar->addWidget(swatch);
        legendBar->addWidget(lbl);
    };

    addLegendItem(CAT_TOURNAMENT_PLAYED);
    addLegendItem(CAT_TOURNAMENT_UNPLAYED);
    addLegendItem(CAT_STANDALONE_UNPLAYED);
    addLegendItem(CAT_STANDALONE_PLAYED);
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

    auto *memberCombo = calendarPage ? calendarPage->findChild<QComboBox *>("calendarMemberCombo") : nullptr;
    const auto *kindCombo = calendarPage ? calendarPage->findChild<QComboBox *>("calendarKindCombo") : nullptr;
    auto *weekTitleLabel = calendarPage ? calendarPage->findChild<QLabel *>("calendarWeekTitleLabel") : nullptr;

    syncMemberCombo(memberCombo, *club);

    const QDate resolvedWeekStart = mondayOfWeek(weekStart.isValid() ? weekStart : QDate::currentDate());
    weekStart = resolvedWeekStart;
    const QDate weekEnd = resolvedWeekStart.addDays(6);

    if (weekTitleLabel) {
        weekTitleLabel->setText(QString("%1 — %2")
                                  .arg(resolvedWeekStart.toString("dd.MM.yyyy"), weekEnd.toString("dd.MM.yyyy")));
    }

    const CalendarFilter filter{
        kindCombo ? kindCombo->currentData().toInt() : CAT_ALL,
        memberCombo ? memberCombo->currentData().toInt() : -1
    };
    const QVector<CalEvent> events = collectWeekEvents(
        *club, resolvedWeekStart, weekEnd, standaloneMatchControls);

    calendarScroll->setWidget(buildCalendarGrid(resolvedWeekStart, events, filter));
}

} // namespace main_window_calendar[cite: 23]