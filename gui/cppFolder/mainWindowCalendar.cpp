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
#include "coach.h"
#include "mainWindowUiHelpers.h"
#include "mainwindow.h"
#include "match.h"
#include "member.h"
#include "player.h"
#include "schedulevalidator.h"
#include "trainingSession.h"

namespace {

using main_window_ui::makeManaged;
using main_window_ui::makeOwned;
using main_window_ui::toQString;

struct CalEvent {
    int kind = 1;
    int id = -1;
    QDate date;
    QTime startTime;
    QTime endTime;
    QString title;
    QString subtitle;
    bool muted = false;
    QVector<int> memberIds;
};

QVector<CalEvent> collectWeekEvents(
    const MainWindow &window,
    const ChessClub &club,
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
            if (auto t = club.findTournamentById(match->getTournamentId())) {
                ctrl = t->getTimeControl();
            }
        } else if (standaloneMatchControls.contains(match->getId())) {
            ctrl = standaloneMatchControls.value(match->getId());
        }

        const int durMin = ScheduleValidator::estimatedMatchDurationMin(ctrl);
        CalEvent ev;
        ev.kind = isTourneyMatch ? 1 : 2;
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
        ev.muted = match->getResult().isPlayed();
        ev.memberIds = {match->getWhitePlayer()->getId(), match->getBlackPlayer()->getId()};
        events.push_back(std::move(ev));
    }

    for (const auto &event : club.getEvents()) {
        auto tr = std::dynamic_pointer_cast<TrainingSession>(event);
        if (!tr || tr->isArchived()) {
            continue;
        }
        std::time_t sEp = 0, eEp = 0;
        QDate d;
        QTime st, et;
        if (!ScheduleValidator::parseTrainingSchedule(*tr, sEp, eEp, &d, &st, &et)
            || d < weekStart || d > weekEnd) {
            continue;
        }

        CalEvent ev;
        ev.kind = 3;
        ev.id = tr->getId();
        ev.date = d;
        ev.startTime = st;
        ev.endTime = et;
        ev.title = toQString(tr->getTitle());
        ev.subtitle = tr->getCoach()
            ? QString("Тренер: %1").arg(QString::fromStdString(tr->getCoach()->getFullName()))
            : QString("Тренировка");
        ev.muted = window.isTrainingMuted(tr->getId());

        if (tr->getCoach()) {
            ev.memberIds.push_back(tr->getCoach()->getId());
        }
        for (const auto &p : tr->getParticipants()) {
            if (p && !ev.memberIds.contains(p->getId())) {
                ev.memberIds.push_back(p->getId());
            }
        }
        events.push_back(std::move(ev));
    }

    return events;
}

void handleCalendarEventClick(
    MainWindow &window,
    const ChessClub &club,
    const QMap<int, Tournament::TimeControl> &standaloneMatchControls,
    int evKind,
    int evId)
{
    if (evKind == 1 || evKind == 2) {
        if (auto m = club.findMatchById(evId)) {
            if (m->getTournamentId() > 0) {
                window.openTournamentMatch(&window, m->getTournamentId(), evId);
            } else {
                const Tournament::TimeControl ctrl =
                    standaloneMatchControls.value(evId, Tournament::TimeControl::Rapid);
                window.openStandaloneMatch(evId, ctrl);
            }
        }
        return;
    }
    window.openTrainingDetailsById(evId);
}

QPushButton *makeEventChip(
    MainWindow &window,
    const ChessClub &club,
    const QMap<int, Tournament::TimeControl> &standaloneMatchControls,
    QWidget *slotCell,
    const CalEvent &ev)
{
    constexpr int squareSize = 14;

    auto *chip = makeOwned<QPushButton>(slotCell);
    chip->setFixedSize(squareSize, squareSize);
    chip->setCursor(Qt::PointingHandCursor);
    chip->setText(QString());

    const QString kindLabel = (ev.kind == 1)
        ? QString("Турнирная партия")
        : ((ev.kind == 2) ? QString("Партия вне турнира") : QString("Тренировка"));

    chip->setToolTip(QString(
        "<b>%1</b> (%2–%3)<br>"
        "<b>Тип:</b> %4<br>"
        "%5")
        .arg(ev.title, ev.startTime.toString("HH:mm"), ev.endTime.toString("HH:mm"), kindLabel, ev.subtitle));

    QString bg = "#6f8360";
    QString border = "#95ad84";
    if (ev.muted) {
        bg = "#5a5848";
        border = "#838068";
    } else if (ev.kind == 1) {
        bg = "#5a7468";
        border = "#7ea090";
    } else if (ev.kind == 3) {
        bg = "#47625d";
        border = "#6d8f88";
    }

    chip->setStyleSheet(QString(
        "QPushButton { background-color: %1; border: 1px solid %2; "
        "border-radius: 3px; padding: 0px; margin: 0px; min-height: 0px; }"
        "QPushButton:hover { border: 2px solid #eef1ea; }")
        .arg(bg, border));

    const int evKind = ev.kind;
    const int evId = ev.id;
    QObject::connect(chip, &QPushButton::clicked, slotCell, [&window, &club, standaloneMatchControls, evKind, evId]() {
        handleCalendarEventClick(window, club, standaloneMatchControls, evKind, evId);
    });
    return chip;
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
    kindCombo->addItem("Все события", 0);
    kindCombo->addItem("Турнирные партии", 1);
    kindCombo->addItem("Партии вне турнира", 2);
    kindCombo->addItem("Тренировки", 3);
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

    auto addLegendItem = [page, legendBar](const QString &hexColor, const QString &borderHex, const QString &labelText) {
        auto *swatch = makeOwned<QWidget>(page);
        swatch->setFixedSize(12, 12);
        swatch->setStyleSheet(QString(
            "background-color: %1; border: 1px solid %2; border-radius: 3px;")
            .arg(hexColor, borderHex));
        auto *lbl = makeOwned<QLabel>(page, labelText);
        lbl->setStyleSheet("font-size: 11px; color: #d5d2e3;");
        legendBar->addWidget(swatch);
        legendBar->addWidget(lbl);
    };

    addLegendItem("#5a7468", "#7ea090", "Турнир");
    addLegendItem("#6f8360", "#95ad84", "Партия");
    addLegendItem("#47625d", "#6d8f88", "Тренировка");
    addLegendItem("#5a5848", "#838068", "Завершено / отменено");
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
    MainWindow &window,
    const ChessClub *club,
    QScrollArea *calendarScroll,
    QWidget *calendarPage,
    QDate &weekStart,
    const QMap<int, Tournament::TimeControl> &standaloneMatchControls)
{
    if (!calendarScroll || !club) {
        return;
    }

    auto *memberCombo = calendarPage ? calendarPage->findChild<QComboBox *>("calendarMemberCombo") : nullptr;
    auto *kindCombo = calendarPage ? calendarPage->findChild<QComboBox *>("calendarKindCombo") : nullptr;
    auto *weekTitleLabel = calendarPage ? calendarPage->findChild<QLabel *>("calendarWeekTitleLabel") : nullptr;

    if (memberCombo) {
        const int prevMember = memberCombo->currentData().toInt();
        const QSignalBlocker blocker(memberCombo);
        memberCombo->clear();
        memberCombo->addItem("Все участники", -1);
        for (const auto &m : club->getPlayers()) {
            if (m && !m->isArchived()) {
                memberCombo->addItem(
                    QString("ID %1 · %2").arg(m->getId()).arg(QString::fromStdString(m->getFullName())),
                    m->getId());
            }
        }
        const int idx = memberCombo->findData(prevMember);
        memberCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    }

    const QDate resolvedWeekStart = mondayOfWeek(weekStart.isValid() ? weekStart : QDate::currentDate());
    weekStart = resolvedWeekStart;
    const QDate weekEnd = resolvedWeekStart.addDays(6);

    if (weekTitleLabel) {
        weekTitleLabel->setText(QString("%1 — %2")
                                  .arg(resolvedWeekStart.toString("dd.MM.yyyy"), weekEnd.toString("dd.MM.yyyy")));
    }

    const int kindFilter = kindCombo ? kindCombo->currentData().toInt() : 0;
    const int memberFilterId = memberCombo ? memberCombo->currentData().toInt() : -1;
    const QVector<CalEvent> events = collectWeekEvents(
        window, *club, resolvedWeekStart, weekEnd, standaloneMatchControls);

    auto *gridContainer = makeManaged<QWidget>();
    auto *grid = makeOwned<QGridLayout>(gridContainer);
    grid->setSpacing(3);
    grid->setContentsMargins(2, 2, 2, 2);

    constexpr int startHour = 8;
    constexpr int endHour = 21;
    constexpr int numHours = endHour - startHour + 1;
    constexpr int cellHeight = 32;
    constexpr int squareSpacing = 3;

    for (int h = 0; h < numHours; ++h) {
        grid->setRowMinimumHeight(h + 1, cellHeight);
        grid->setRowStretch(h + 1, 1);
    }
    for (int c = 0; c < 7; ++c) {
        grid->setColumnStretch(c + 1, 1);
    }

    auto *corner = makeOwned<QLabel>(gridContainer, "Время");
    corner->setFixedWidth(52);
    corner->setAlignment(Qt::AlignCenter);
    corner->setStyleSheet("font-size: 11px; font-weight: 700; color: #b8b5c8; padding: 2px;");
    grid->addWidget(corner, 0, 0);

    const QStringList dayNames = {"Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс"};
    const QDate today = QDate::currentDate();

    for (int col = 0; col < 7; ++col) {
        const QDate dayDate = resolvedWeekStart.addDays(col);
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

    for (int h = startHour; h <= endHour; ++h) {
        const int rowIdx = h - startHour + 1;
        auto *timeLbl = makeOwned<QLabel>(gridContainer, QString("%1:00").arg(h, 2, 10, QChar('0')));
        timeLbl->setFixedWidth(52);
        timeLbl->setAlignment(Qt::AlignVCenter | Qt::AlignHCenter);
        timeLbl->setStyleSheet("font-size: 11px; color: #b8b5c8; font-weight: 600;");
        grid->addWidget(timeLbl, rowIdx, 0);

        for (int col = 0; col < 7; ++col) {
            const QDate dayDate = resolvedWeekStart.addDays(col);
            auto *slotCell = makeOwned<QWidget>(gridContainer);
            slotCell->setMinimumSize(110, cellHeight);
            slotCell->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            slotCell->setStyleSheet(
                "QWidget#calSlotCell { background-color: #353846; border: 1px solid #484c5e; border-radius: 5px; }");
            slotCell->setObjectName("calSlotCell");

            auto *cellLayout = makeOwned<QHBoxLayout>(slotCell);
            cellLayout->setContentsMargins(5, 3, 5, 3);
            cellLayout->setSpacing(squareSpacing);
            cellLayout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

            for (const auto &ev : events) {
                const bool matchesSlot = (ev.date == dayDate) && (ev.startTime.hour() == h)
                    && (kindFilter == 0 || ev.kind == kindFilter)
                    && (memberFilterId <= 0 || ev.memberIds.contains(memberFilterId));
                if (matchesSlot) {
                    cellLayout->addWidget(makeEventChip(
                        window, *club, standaloneMatchControls, slotCell, ev));
                }
            }

            cellLayout->addStretch();
            grid->addWidget(slotCell, rowIdx, col + 1);
        }
    }

    calendarScroll->setWidget(gridContainer);
}

} // namespace main_window_calendar