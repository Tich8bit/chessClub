#include "mainWindowMatches.h"

#include <QComboBox>
#include <QDate>
#include <QDateTime>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMap>
#include <QMessageBox>
#include <QModelIndex>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QStatusBar>
#include <QTableView>
#include <QTextEdit>
#include <QTime>
#include <QTimeEdit>
#include <QVariant>
#include <QVBoxLayout>
#include <QVector>

#include <chrono>
#include <ctime>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include "chestablemodel.h"
#include "chessClub.h"
#include "clubMatchService.h"
#include "exceptions/exception.h"
#include "gamedialog.h"
#include "mainWindowUiHelpers.h"
#include "mainwindow.h"
#include "match.h"
#include "matchResult.h"
#include "matchprotocol.h"
#include "player.h"
#include "schedulevalidator.h"
#include "tournament.h"
#include "tournamentDraw.h"

namespace {

using main_window_ui::configureFixedTable;
using main_window_ui::isMatchInPast;
using main_window_ui::makeManaged;
using main_window_ui::makeOwned;
using main_window_ui::playerNameOrDash;
using main_window_ui::prepareSpinAndEditWidgets;
using main_window_ui::toQString;
using tournament_draw::applyTournamentEloIfCompleted;
using tournament_draw::eloAppliedTournaments;
using tournament_draw::isTournamentCompleted;

template <typename Enum>
constexpr auto toUnderlyingValue(Enum e) noexcept
{
#if __cplusplus >= 202302L
    return std::to_underlying(e);
#else
    return static_cast<std::underlying_type_t<Enum>>(e);
#endif
}

struct SlotWidgets {
    const QDateEdit *dateEdit = nullptr;
    const QTimeEdit *timeEdit = nullptr;
    const QComboBox *controlCombo = nullptr;
    QComboBox *whiteCombo = nullptr;
    QComboBox *blackCombo = nullptr;
    QLabel *availabilityHint = nullptr;
    QPushButton *okBtn = nullptr;
};

struct NewMatchDraft {
    int whiteId = -1;
    int blackId = -1;
    Tournament::TimeControl control = Tournament::TimeControl::Rapid;
    QDate dateVal;
    QTime timeVal;
};

QDateTime normalizedCurrentMinute()
{
    const QDateTime now = QDateTime::currentDateTime();
    return QDateTime(now.date(), QTime(now.time().hour(), now.time().minute(), 0));
}

QDateTime defaultUpcomingMatchDateTime()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime candidate = now.addSecs(30 * 60);
    if (candidate.date() != now.date()) {
        return QDateTime(candidate.date(), QTime(10, 0, 0));
    }
    return QDateTime(candidate.date(), QTime(candidate.time().hour(), candidate.time().minute(), 0));
}

bool isDateTimeInPast(const QDate &dateVal, const QTime &timeVal)
{
    if (!dateVal.isValid() || !timeVal.isValid()) {
        return true;
    }
    const QDateTime chosen(dateVal, QTime(timeVal.hour(), timeVal.minute(), 0));
    return chosen < normalizedCurrentMinute();
}

bool askRuConfirm(QWidget *parent,
                  const QString &title,
                  const QString &text,
                  const QString &yesText = QStringLiteral("Да"),
                  const QString &noText = QStringLiteral("Нет"))
{
    QMessageBox box(parent);
    box.setWindowTitle(title);
    box.setText(text);
    box.setIcon(QMessageBox::Question);
    auto *yesBtn = box.addButton(yesText, QMessageBox::AcceptRole);
    box.addButton(noText, QMessageBox::RejectRole);
    box.setDefaultButton(yesBtn);
    box.exec();
    return box.clickedButton() == yesBtn;
}

int selectedMatchId(const MainWindowTab &tab)
{
    if (!tab.view || !tab.view->selectionModel() || !tab.proxy || !tab.model) {
        return -1;
    }

    const QModelIndex current = tab.view->selectionModel()->currentIndex();
    if (!current.isValid()) {
        return -1;
    }

    const QModelIndex source = tab.proxy->mapToSource(current);
    return tab.model->idAt(source.row());
}

std::time_t slotStartEpoch(const QDateEdit *dateEdit, const QTimeEdit *timeEdit)
{
    return ScheduleValidator::toLocalEpoch(
        dateEdit->date().year(), dateEdit->date().month(), dateEdit->date().day(),
        timeEdit->time().hour(), timeEdit->time().minute(), 0);
}

bool isPlayerFreeAtSlot(const chessClub &club,
                        const QString &label,
                        const QDateEdit *dateEdit,
                        const QTimeEdit *timeEdit,
                        Tournament::TimeControl control,
                        int playerId)
{
    if (playerId <= 0 || !dateEdit || !timeEdit) {
        return false;
    }
    if (isDateTimeInPast(dateEdit->date(), timeEdit->time())) {
        return false;
    }

    const std::time_t startEpoch = slotStartEpoch(dateEdit, timeEdit);
    const std::time_t endEpoch = startEpoch
        + static_cast<std::time_t>(ScheduleValidator::estimatedMatchDurationMin(control)) * 60;

    ScheduleSlot slot;
    slot.kind = ScheduleEventKind::Match;
    slot.start = startEpoch;
    slot.end = endEpoch;
    slot.memberIds = {playerId};
    slot.label = label;

    return !ScheduleValidator::findConflict(club, slot).hasConflict;
}

void fillPlayerCombo(QComboBox *combo,
                     const QVector<std::shared_ptr<Player>> &players,
                     int preferredId,
                     int excludeId = -1)
{
    const QSignalBlocker blocker(combo);
    combo->clear();

    for (const auto &p : players) {
        if (!p) {
            continue;
        }
        const QString text = QStringLiteral("ID %1 · %2 (рейтинг %3)")
                                 .arg(p->getId())
                                 .arg(QString::fromStdString(p->getFullName()))
                                 .arg(p->getRatings().getClassical());
        combo->addItem(text, p->getId());
    }

    if (const int idx = combo->findData(preferredId); idx >= 0 && combo->itemData(idx).toInt() != excludeId) {
        combo->setCurrentIndex(idx);
        return;
    }

    for (int i = 0; i < combo->count(); ++i) {
        if (combo->itemData(i).toInt() != excludeId) {
            combo->setCurrentIndex(i);
            return;
        }
    }

    if (combo->count() > 0) {
        combo->setCurrentIndex(0);
    }
}

QVector<std::shared_ptr<Player>> activePlayers(const chessClub &club)
{
    QVector<std::shared_ptr<Player>> result;
    for (const auto &player : club.getPlayers()) {
        if (player && !player->isArchived()) {
            result.push_back(player);
        }
    }
    return result;
}

Tournament::TimeControl resolveMatchControl(const chessClub &club,
                                          int matchId,
                                          const std::shared_ptr<Match> &match,
                                          const QMap<int, Tournament::TimeControl> &standaloneControls)
{
    if (match && match->getTournamentId() > 0) {
        if (auto tournament = club.findEventById(match->getTournamentId())) {
            return tournament->getTimeControl();
        }
    } else if (standaloneControls.contains(matchId)) {
        return standaloneControls.value(matchId);
    }
    return Tournament::TimeControl::Rapid;
}

QString timeControlLabel(Tournament::TimeControl control)
{
    using enum Tournament::TimeControl;
    switch (control) {
    case Blitz:   return QStringLiteral("Блиц");
    case Rapid:   return QStringLiteral("Рапид");
    case Classic: return QStringLiteral("Классика");
    }
    return QStringLiteral("Рапид");
}

void applyEloIfTournamentFinished(const MainWindow &win,
                                  const chessClub &club,
                                  const std::shared_ptr<Match> &match,
                                  bool readOnly)
{
    if (readOnly || !match || match->getTournamentId() <= 0) {
        return;
    }
    auto tournament = club.findEventById(match->getTournamentId());
    if (!tournament || !isTournamentCompleted(tournament)) {
        return;
    }
    if (!eloAppliedTournaments().contains(tournament->getId())) {
        applyTournamentEloIfCompleted(tournament);
        win.logAction(QStringLiteral("начислен/списан ELO за завершение турнира ID=%1")
                          .arg(tournament->getId()));
    }
}

void showProtocolTextDialog(MainWindow &win, const QString &title, const QString &text)
{
    QDialog dialog(&win);
    dialog.setWindowTitle(title);
    dialog.resize(620, 520);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *viewer = makeOwned<QTextEdit>(&dialog);
    viewer->setReadOnly(true);
    viewer->setLineWrapMode(QTextEdit::NoWrap);
    viewer->setPlainText(text);

    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    auto *btnRow = makeManaged<QHBoxLayout>();
    btnRow->addStretch();
    btnRow->addWidget(closeBtn);

    layout->addWidget(viewer, 1);
    layout->addLayout(btnRow);
    QObject::connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

QString extractReasonText(const MatchResult &res)
{
    if (!res.isPlayed()) {
        return QStringLiteral("—");
    }
    QString reason = QString::fromStdString(res.reasonToString()).trimmed();
    if (!reason.isEmpty()) {
        return reason;
    }
    const QString detailed = QString::fromStdString(res.toDetailedString()).trimmed();
    if (const int openIdx = detailed.indexOf('('); openIdx >= 0) {
        if (const int closeIdx = detailed.lastIndexOf(')'); closeIdx > openIdx + 1) {
            reason = detailed.mid(openIdx + 1, closeIdx - openIdx - 1).trimmed();
        }
    }
    return reason.isEmpty() ? QStringLiteral("мат") : reason;
}

QString matchResultLabel(const Match &match)
{
    const MatchResult &res = match.getResult();
    if (!res.isPlayed()) {
        return QStringLiteral("—");
    }
    using enum MatchResult::Result;
    switch (res.getResult()) {
    case WhiteWin: return QStringLiteral("победа белых");
    case BlackWin: return QStringLiteral("победа чёрных");
    case Draw:     return QStringLiteral("ничья");
    default: {
        const QString detailed = QString::fromStdString(res.toDetailedString()).trimmed();
        return detailed.isEmpty() ? QStringLiteral("завершена") : detailed;
    }
    }
}

QString matchReasonLabel(const Match &match)
{
    return match.getResult().isPlayed() ? extractReasonText(match.getResult()) : QStringLiteral("—");
}

QString matchStatusLabel(const Match &match)
{
    return match.getResult().isPlayed() ? QStringLiteral("Сыграна") : QStringLiteral("Не сыграна");
}

bool isArchivedPlayer(const std::shared_ptr<Player> &player)
{
    return player && player->isArchived();
}

void syncTournamentFilter(const chessClub &club, QComboBox *tournamentFilter)
{
    if (!tournamentFilter) {
        return;
    }
    const int prevVal = tournamentFilter->currentData().toInt();
    const QSignalBlocker blocker(tournamentFilter);
    tournamentFilter->clear();
    tournamentFilter->addItem(QStringLiteral("Все матчи"), -999);
    tournamentFilter->addItem(QStringLiteral("Вне турнира"), 0);
    for (const auto &tournament : club.getEvents()) {
        if (tournament && !tournament->isArchived()) {
            tournamentFilter->addItem(
                QStringLiteral("Турнир #%1 · %2").arg(tournament->getId()).arg(toQString(tournament->getTitle())),
                tournament->getId());
        }
    }
    const int foundIdx = tournamentFilter->findData(prevVal);
    tournamentFilter->setCurrentIndex(foundIdx >= 0 ? foundIdx : 0);
}

bool matchesFilterCriteria(const Match &match, int filterMode, int tournamentFilterId)
{
    if (match.isArchived()) {
        return false;
    }
    if (const int tid = match.getTournamentId();
        (tournamentFilterId == 0 && tid > 0) || (tournamentFilterId > 0 && tid != tournamentFilterId)) {
        return false;
    }
    const bool played = match.getResult().isPlayed();
    return !((filterMode == 1 && played) || (filterMode == 2 && !played));
}

ChessTableModel::Row buildMatchRow(const chessClub &club,
                                   const std::shared_ptr<Match> &matchPtr,
                                   const QMap<int, Tournament::TimeControl> &standaloneControls)
{
    const Match &match = *matchPtr;
    const int tid = match.getTournamentId();
    const bool whiteArchived = isArchivedPlayer(match.getWhitePlayer());
    const bool blackArchived = isArchivedPlayer(match.getBlackPlayer());
    const QString whiteName = playerNameOrDash(match.getWhitePlayer());
    const QString blackName = playerNameOrDash(match.getBlackPlayer());
    const QString dateStr = QString::fromStdString(match.getDate().toString());
    const QString controlStr = timeControlLabel(
        resolveMatchControl(club, match.getId(), matchPtr, standaloneControls));
    const QString statusStr = matchStatusLabel(match);
    const QString resultStr = matchResultLabel(match);
    const QString reasonStr = matchReasonLabel(match);
    const QString tournamentStr = tid > 0 ? QString::number(tid) : QStringLiteral("—");

    ChessTableModel::Row row;
    row.id = match.getId();
    row.muted = false;
    row.mutedColumns = {false, whiteArchived, blackArchived, false, false, false, false, false, false};
    row.text = QStringList{
        QString::number(match.getId()), whiteName, blackName, dateStr, controlStr,
        statusStr, resultStr, reasonStr, tournamentStr
    };
    row.values = QVector<QVariant>{
        match.getId(), whiteName, blackName, dateStr, controlStr,
        statusStr, resultStr, reasonStr, tid
    };
    return row;
}

void updateOkButtonState(const QComboBox *whiteCombo,
                         const QComboBox *blackCombo,
                         QPushButton *okBtn,
                         bool inPast,
                         int freeCount)
{
    if (!okBtn) {
        return;
    }
    const bool ok = !inPast && freeCount >= 2 && whiteCombo->count() >= 2
        && whiteCombo->currentData().toInt() != blackCombo->currentData().toInt();
    okBtn->setEnabled(ok);
}

void ensureDifferentBlackPlayer(const QComboBox *whiteCombo, QComboBox *blackCombo)
{
    if (const int wId = whiteCombo->currentData().toInt();
        blackCombo->currentData().toInt() == wId && blackCombo->count() > 1) {
        for (int i = 0; i < blackCombo->count(); ++i) {
            if (blackCombo->itemData(i).toInt() != wId) {
                blackCombo->setCurrentIndex(i);
                break;
            }
        }
    }
}

void populateFreePlayers(const chessClub &club,
                         const QString &label,
                         const QVector<std::shared_ptr<Player>> &allPlayers,
                         const SlotWidgets &widgets)
{
    const int prevWhiteId = widgets.whiteCombo->currentData().toInt();
    const int prevBlackId = widgets.blackCombo->currentData().toInt();
    const auto ctrl = static_cast<Tournament::TimeControl>(widgets.controlCombo->currentData().toInt());
    const bool inPast = isDateTimeInPast(widgets.dateEdit->date(), widgets.timeEdit->time());

    QVector<std::shared_ptr<Player>> freePlayers;
    if (!inPast) {
        for (const auto &p : allPlayers) {
            if (isPlayerFreeAtSlot(club, label, widgets.dateEdit, widgets.timeEdit, ctrl, p->getId())) {
                freePlayers.push_back(p);
            }
        }
    }

    fillPlayerCombo(widgets.whiteCombo, freePlayers, prevWhiteId);
    fillPlayerCombo(widgets.blackCombo, freePlayers, prevBlackId, widgets.whiteCombo->currentData().toInt());

    if (inPast) {
        widgets.availabilityHint->setText(QStringLiteral("Нельзя выбрать прошедшее время. Выберите текущее или будущее время."));
    } else {
        widgets.availabilityHint->setText(QStringLiteral("Свободных игроков на выбранный интервал: %1 из %2")
                                              .arg(freePlayers.size())
                                              .arg(allPlayers.size()));
    }

    updateOkButtonState(widgets.whiteCombo, widgets.blackCombo, widgets.okBtn, inPast,
                        static_cast<int>(freePlayers.size()));
}

void persistCreatedStandaloneMatch(MainWindow &win,
                                   chessClub &club,
                                   QMap<int, Tournament::TimeControl> &standaloneControls,
                                   const NewMatchDraft &draft)
{
    if (isDateTimeInPast(draft.dateVal, draft.timeVal)) {
        throw ChessException("Нельзя создать партию в прошлом времени.");
    }

    const std::time_t startEpoch = ScheduleValidator::toLocalEpoch(
        draft.dateVal.year(), draft.dateVal.month(), draft.dateVal.day(),
        draft.timeVal.hour(), draft.timeVal.minute(), 0);
    const std::time_t endEpoch = startEpoch
        + static_cast<std::time_t>(ScheduleValidator::estimatedMatchDurationMin(draft.control)) * 60;

    ScheduleSlot candidate;
    candidate.kind = ScheduleEventKind::Match;
    candidate.start = startEpoch;
    candidate.end = endEpoch;
    candidate.memberIds = {draft.whiteId, draft.blackId};
    candidate.label = QStringLiteral("Партия вне турнира");

    if (const ScheduleConflict conflict = ScheduleValidator::findConflict(club, candidate);
        conflict.hasConflict) {
        QMessageBox::warning(&win, QStringLiteral("Время занято"), conflict.reason);
        return;
    }

    auto white = club.findPlayerById(draft.whiteId);
    auto black = club.findPlayerById(draft.blackId);
    if (!white || !black) {
        QMessageBox::information(&win, QStringLiteral("chessClub"), QStringLiteral("Игроки не найдены."));
        return;
    }

    const int id = club.nextMatchId();
    const DateTime date(draft.dateVal.day(), draft.dateVal.month(), draft.dateVal.year(),
                        draft.timeVal.hour(), draft.timeVal.minute(), 0);
    club.matchesService().createMatch(id, white, black, date);
    standaloneControls.insert(id, draft.control);

    win.logAction(QStringLiteral("создана партия вне турнира ID=%1").arg(id));
    win.autoPersist();
    win.refreshAll();
    win.statusBar()->showMessage(QStringLiteral("Партия создана, ID %1").arg(id), 4000);
}

} // namespace

namespace main_window_matches {

void addMatch(MainWindow &win,
              chessClub &club,
              QMap<int, Tournament::TimeControl> &standaloneControls)
{
    const QVector<std::shared_ptr<Player>> allPlayers = activePlayers(club);
    if (allPlayers.size() < 2) {
        QMessageBox::information(&win, QStringLiteral("chessClub"),
                               QStringLiteral("Для создания партии нужно минимум 2 активных игрока на вкладке «Игроки»."));
        return;
    }

    QDialog dialog(&win);
    dialog.setWindowTitle(QStringLiteral("Новая партия (вне турнира)"));
    dialog.resize(450, 275);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *form = makeManaged<QFormLayout>();

    auto *controlCombo = makeOwned<QComboBox>(&dialog);
    controlCombo->addItem(QStringLiteral("Блиц (3:00)"), toUnderlyingValue(Tournament::TimeControl::Blitz));
    controlCombo->addItem(QStringLiteral("Рапид (10:00)"), toUnderlyingValue(Tournament::TimeControl::Rapid));
    controlCombo->addItem(QStringLiteral("Классика (30:00)"), toUnderlyingValue(Tournament::TimeControl::Classic));
    controlCombo->setCurrentIndex(1);

    const QDateTime initialDt = defaultUpcomingMatchDateTime();
    const QDate today = QDate::currentDate();

    auto *dateEdit = makeOwned<QDateEdit>(&dialog, initialDt.date());
    dateEdit->setMinimumDate(today);
    dateEdit->setCalendarPopup(true);
    dateEdit->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));

    auto *timeEdit = makeOwned<QTimeEdit>(&dialog, initialDt.time());
    timeEdit->setDisplayFormat(QStringLiteral("HH:mm"));

    auto *whiteCombo = makeOwned<QComboBox>(&dialog);
    auto *blackCombo = makeOwned<QComboBox>(&dialog);
    auto *availabilityHint = makeOwned<QLabel>(&dialog);
    availabilityHint->setWordWrap(true);

    prepareSpinAndEditWidgets(&dialog);

    auto *btnBox = makeOwned<QDialogButtonBox>(&dialog, QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *okBtn = btnBox->button(QDialogButtonBox::Ok);

    form->addRow(QStringLiteral("Дата:"), dateEdit);
    form->addRow(QStringLiteral("Время:"), timeEdit);
    form->addRow(QStringLiteral("Контроль:"), controlCombo);
    form->addRow(QStringLiteral("Белые:"), whiteCombo);
    form->addRow(QStringLiteral("Чёрные:"), blackCombo);
    layout->addLayout(form);
    layout->addWidget(availabilityHint);
    layout->addWidget(btnBox);

    const SlotWidgets slotUi{dateEdit, timeEdit, controlCombo, whiteCombo, blackCombo, availabilityHint, okBtn};

    auto refreshCombos = [&club, &dialog, &allPlayers, slotUi]() {
        populateFreePlayers(club, dialog.windowTitle(), allPlayers, slotUi);
    };

    QObject::connect(dateEdit, &QDateEdit::dateChanged, &dialog, [timeEdit, refreshCombos](const QDate &newDate) {
        if (newDate == QDate::currentDate() && isDateTimeInPast(newDate, timeEdit->time())) {
            const QDateTime nextDt = defaultUpcomingMatchDateTime();
            const QSignalBlocker blocker(timeEdit);
            timeEdit->setTime(nextDt.date() == newDate ? nextDt.time() : normalizedCurrentMinute().time());
        }
        refreshCombos();
    });
    QObject::connect(timeEdit, &QTimeEdit::timeChanged, &dialog, refreshCombos);
    QObject::connect(controlCombo, &QComboBox::currentIndexChanged, &dialog, refreshCombos);
    QObject::connect(whiteCombo, &QComboBox::currentIndexChanged, &dialog,
                     [whiteCombo, blackCombo, dateEdit, timeEdit, okBtn]() {
        ensureDifferentBlackPlayer(whiteCombo, blackCombo);
        const bool inPast = isDateTimeInPast(dateEdit->date(), timeEdit->time());
        updateOkButtonState(whiteCombo, blackCombo, okBtn, inPast, blackCombo->count());
    });
    QObject::connect(blackCombo, &QComboBox::currentIndexChanged, &dialog,
                     [whiteCombo, blackCombo, dateEdit, timeEdit, okBtn]() {
        const bool inPast = isDateTimeInPast(dateEdit->date(), timeEdit->time());
        updateOkButtonState(whiteCombo, blackCombo, okBtn, inPast, blackCombo->count());
    });

    refreshCombos();

    QObject::connect(btnBox, &QDialogButtonBox::accepted, &dialog, [&dialog, dateEdit, timeEdit, whiteCombo, blackCombo]() {
        if (isDateTimeInPast(dateEdit->date(), timeEdit->time())) {
            QMessageBox::warning(&dialog, QStringLiteral("Проверка времени"),
                                 QStringLiteral("Нельзя назначить партию раньше текущего времени."));
            return;
        }
        if (whiteCombo->currentData().toInt() == blackCombo->currentData().toInt()) {
            QMessageBox::warning(&dialog, QStringLiteral("Проверка игроков"),
                                 QStringLiteral("Игрок не может сыграть партию сам с собой. Выберите разных игроков."));
            return;
        }
        dialog.accept();
    });
    QObject::connect(btnBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    try {
        const NewMatchDraft draft{
            whiteCombo->currentData().toInt(),
            blackCombo->currentData().toInt(),
            static_cast<Tournament::TimeControl>(controlCombo->currentData().toInt()),
            dateEdit->date(),
            timeEdit->time()
        };
        persistCreatedStandaloneMatch(win, club, standaloneControls, draft);
    } catch (const ChessException &e) {
        QMessageBox::warning(&win, QStringLiteral("Ошибка создания партии"), e.what());
    }
}

void playMatch(MainWindow &win,
               chessClub &club,
               const MainWindowTab &matchesTab,
               const QMap<int, Tournament::TimeControl> &standaloneControls)
{
    const int id = selectedMatchId(matchesTab);
    if (id < 0) {
        QMessageBox::information(&win, QStringLiteral("chessClub"), QStringLiteral("Выберите партию в таблице."));
        return;
    }

    auto match = club.findMatchById(id);
    if (!match) {
        QMessageBox::information(&win, QStringLiteral("chessClub"), QStringLiteral("Партия не найдена."));
        return;
    }
    if (match->getWhitePlayer() && match->getBlackPlayer()
        && match->getWhitePlayer()->getId() == match->getBlackPlayer()->getId()) {
        QMessageBox::information(&win, QStringLiteral("chessClub"),
                               QStringLiteral("Некорректная партия: игрок не может играть сам с собой."));
        return;
    }
    if (!match->hasGame()) {
        QMessageBox::information(&win, QStringLiteral("chessClub"),
                               QStringLiteral("У этой партии нет истории ходов (она импортирована из старого формата)."));
        return;
    }

    const Tournament::TimeControl control = resolveMatchControl(club, id, match, standaloneControls);
    const bool readOnly = isMatchInPast(*match);

    GameDialog dialog(&club, id, control, &win, readOnly);
    dialog.exec();

    applyEloIfTournamentFinished(win, club, match, readOnly);
    win.autoPersist();
    win.refreshAll();
}

void deleteMatch(MainWindow &win,
                 chessClub &club,
                 const MainWindowTab &matchesTab,
                 QMap<int, Tournament::TimeControl> &standaloneControls)
{
    const int id = selectedMatchId(matchesTab);
    if (id < 0) {
        QMessageBox::information(&win, QStringLiteral("chessClub"), QStringLiteral("Выберите партию в таблице."));
        return;
    }

    auto match = club.findMatchById(id);
    if (!match) {
        QMessageBox::information(&win, QStringLiteral("chessClub"), QStringLiteral("Партия не найдена."));
        return;
    }

    if (match->getResult().isPlayed()) {
        QMessageBox::warning(&win, QStringLiteral("Удаление невозможно"),
                             QStringLiteral("Сыгранную партию удалить нельзя."));
        return;
    }

    if (!askRuConfirm(&win, QStringLiteral("Удаление"),
                      QStringLiteral("Удалить несыгранную партию ID %1?").arg(id))) {
        return;
    }

    if (!club.removeMatch(id)) {
        QMessageBox::information(&win, QStringLiteral("chessClub"), QStringLiteral("Партия не найдена."));
        return;
    }

    standaloneControls.remove(id);
    win.logAction(QStringLiteral("удалена партия ID=%1").arg(id));
    win.autoPersist();
    win.refreshAll();
    win.statusBar()->showMessage(QStringLiteral("Партия удалена."), 4000);
}

void saveMatchProtocolAction(MainWindow &win,
                             const chessClub &club,
                             const MainWindowTab &matchesTab)
{
    const int id = selectedMatchId(matchesTab);
    if (id < 0) {
        QMessageBox::information(&win, QStringLiteral("chessClub"),
                               QStringLiteral("Выберите партию в таблице."));
        return;
    }

    auto match = club.findMatchById(id);
    if (!match) {
        QMessageBox::information(&win, QStringLiteral("chessClub"), QStringLiteral("Партия не найдена."));
        return;
    }

    try {
        const std::string savedPath = match_protocol::saveMatchProtocol(club, *match);
        const QString nativePath = QDir::toNativeSeparators(QString::fromStdString(savedPath));
        win.logAction(QStringLiteral("сохранён протокол партии ID=%1").arg(id));
        win.statusBar()->showMessage(QStringLiteral("Протокол сохранён: %1").arg(nativePath), 5000);
        QMessageBox::information(&win, QStringLiteral("chessClub"),
                               QStringLiteral("Протокол сохранён в файл:\n%1").arg(nativePath));
    } catch (const ChessException &e) {
        QMessageBox::warning(&win, QStringLiteral("Ошибка протокола"), e.what());
    }
}

void viewMatchProtocolAction(MainWindow &win,
                             const chessClub &club,
                             const MainWindowTab &matchesTab)
{
    const int id = selectedMatchId(matchesTab);
    if (id < 0) {
        QMessageBox::information(&win, QStringLiteral("chessClub"), QStringLiteral("Выберите партию в таблице."));
        return;
    }

    auto match = club.findMatchById(id);
    if (!match) {
        QMessageBox::information(&win, QStringLiteral("chessClub"), QStringLiteral("Партия не найдена."));
        return;
    }

    if (const QString path = QString::fromStdString(match_protocol::defaultProtocolFilePath(id));
        QFile::exists(path)) {
        if (QFile file(path); file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            showProtocolTextDialog(win, QStringLiteral("Протокол партии #%1").arg(id),
                                   QString::fromUtf8(file.readAll()));
        } else {
            QMessageBox::warning(&win, QStringLiteral("Ошибка чтения"),
                                 QStringLiteral("Не удалось открыть файл:\n%1").arg(QDir::toNativeSeparators(path)));
        }
        return;
    }

    showProtocolTextDialog(win, QStringLiteral("Протокол партии #%1").arg(id),
                           QString::fromStdString(match_protocol::buildProtocolText(club, *match)));
}

void refreshMatches(const chessClub &club,
                    MainWindowTab &matchesTab,
                    const QMap<int, Tournament::TimeControl> &standaloneControls)
{
    if (!matchesTab.model || !matchesTab.view) {
        return;
    }

    auto *tournamentFilter = matchesTab.view->parentWidget()
        ? matchesTab.view->parentWidget()->findChild<QComboBox *>(QStringLiteral("matchTournamentFilter"))
        : nullptr;
    syncTournamentFilter(club, tournamentFilter);

    const int filterMode = matchesTab.statusFilter ? matchesTab.statusFilter->currentData().toInt() : 0;
    const int tournamentFilterId = tournamentFilter ? tournamentFilter->currentData().toInt() : -999;

    QVector<ChessTableModel::Row> rows;
    for (const auto &match : club.getMatches()) {
        if (match && matchesFilterCriteria(*match, filterMode, tournamentFilterId)) {
            rows.push_back(buildMatchRow(club, match, standaloneControls));
        }
    }

    matchesTab.model->resetRows(
        {QStringLiteral("ID"), QStringLiteral("Белые"), QStringLiteral("Чёрные"),
         QStringLiteral("Дата"), QStringLiteral("Контроль"), QStringLiteral("Статус"),
         QStringLiteral("Результат"), QStringLiteral("Причина"), QStringLiteral("Турнир")}, rows);
    configureFixedTable(matchesTab.view, {65, 195, 195, 160, 105, 115, 145, 140, 85});
}

}