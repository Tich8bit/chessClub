#include "mainWindowPlayers.h"

#include <QAbstractItemView>
#include <QColor>
#include <QDialog>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextEdit>
#include <QVariant>
#include <QVBoxLayout>
#include <QVector>

#include <memory>
#include <string>
#include <vector>

#include "analytics.h"
#include "chestablemodel.h"
#include "chessClub.h"
#include "dialogs.h"
#include "exceptions/exception.h"
#include "mainWindowUiHelpers.h"
#include "mainwindow.h"
#include "match.h"
#include "matchResult.h"
#include "player.h"

namespace {

using main_window_ui::configureFixedTable;
using main_window_ui::makeCenteredTableItem;
using main_window_ui::makeManaged;
using main_window_ui::makeOwned;
using main_window_ui::makeTableItem;
using main_window_ui::playerNameOrDash;
using main_window_ui::prepareSpinAndEditWidgets;

bool isArchivedPlayer(const std::shared_ptr<Player> &player)
{
    return player && player->isArchived();
}

void styleArchivedItem(QTableWidgetItem *item, bool archived)
{
    if (!item || !archived) {
        return;
    }
    item->setForeground(QColor(QStringLiteral("#8e8a9c")));
    QFont f = item->font();
    f.setItalic(true);
    item->setFont(f);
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

bool askPlayerDeleteConfirm(QWidget *parent, int id)
{
    QMessageBox box(parent);
    box.setWindowTitle(QStringLiteral("Удаление"));
    box.setText(QStringLiteral("Удалить игрока ID %1? При наличии истории он будет перемещён в архив.").arg(id));
    box.setIcon(QMessageBox::Question);
    auto *yesBtn = box.addButton(QStringLiteral("Да"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("Нет"), QMessageBox::RejectRole);
    box.setDefaultButton(yesBtn);
    box.exec();
    return box.clickedButton() == yesBtn;
}

QString resolveMatchOutcome(const MatchResult &result, bool isWhite)
{
    if (!result.isPlayed()) {
        return QStringLiteral("—");
    }
    const double score = isWhite ? result.getWhiteScore() : result.getBlackScore();
    if (score >= 1.0) {
        return QStringLiteral("победа");
    }
    if (score > 0.0) {
        return QStringLiteral("ничья");
    }
    return QStringLiteral("поражение");
}

QString resolveTournamentLabel(const chessClub &club, int tournamentId)
{
    if (tournamentId <= 0) {
        return QStringLiteral("—");
    }
    if (auto tournament = club.findEventById(tournamentId)) {
        return QString::fromStdString(std::string(tournament->getTitle()));
    }
    return QStringLiteral("Турнир #%1").arg(tournamentId);
}

void populatePlayerHistoryTable(QTableWidget *matchesTable,
                                const chessClub &club,
                                int playerId,
                                const std::vector<std::shared_ptr<Match>> &matches)
{
    matchesTable->setRowCount(static_cast<int>(matches.size()));
    for (int i = 0; i < static_cast<int>(matches.size()); ++i) {
        const auto &match = matches[static_cast<size_t>(i)];
        if (!match) {
            continue;
        }
        const bool isWhite = match->getWhitePlayer() && match->getWhitePlayer()->getId() == playerId;
        auto opponent = isWhite ? match->getBlackPlayer() : match->getWhitePlayer();
        const bool oppArchived = isArchivedPlayer(opponent);
        const auto result = match->getResult();
        const QString outcome = resolveMatchOutcome(result, isWhite);
        const QString reason = result.isPlayed() ? extractReasonText(result) : QStringLiteral("—");
        const auto tournamentLabel = resolveTournamentLabel(club, match->getTournamentId());

        auto *oppItem = makeTableItem(
            playerNameOrDash(opponent) + (oppArchived ? QStringLiteral(" [архив]") : QString()));
        styleArchivedItem(oppItem, oppArchived);

        matchesTable->setItem(i, 0, makeCenteredTableItem(QString::fromStdString(match->getDate().toString())));
        matchesTable->setItem(i, 1, makeCenteredTableItem(isWhite ? QStringLiteral("белые") : QStringLiteral("чёрные")));
        matchesTable->setItem(i, 2, oppItem);
        matchesTable->setItem(i, 3, makeCenteredTableItem(outcome));
        matchesTable->setItem(i, 4, makeCenteredTableItem(reason));
        matchesTable->setItem(i, 5, makeTableItem(tournamentLabel));
    }

    configureFixedTable(matchesTable, {155, 85, 195, 125, 150, 145});
}

} // namespace

namespace main_window_players {

QStringList playerHeaders()
{
    return {
        QStringLiteral("ID"), QStringLiteral("ФИО"), QStringLiteral("Классика"),
        QStringLiteral("Рапид"), QStringLiteral("Блиц"), QStringLiteral("В"),
        QStringLiteral("Н"), QStringLiteral("П")
    };
}

void refreshPlayers(const MainWindow &window, const chessClub &club, MainWindowTab &playersTab)
{
    (void)window;
    QVector<ChessTableModel::Row> rows;

    for (const auto &player : club.getPlayers()) {
        if (!player || player->isArchived()) {
            continue;
        }

        const QString fullName = QString::fromStdString(player->getFullName());
        const int c = player->getRatings().getClassical();
        const int r = player->getRatings().getRapid();
        const int b = player->getRatings().getBlitz();

        ChessTableModel::Row row;
        row.id = player->getId();
        row.muted = false;
        row.text = QStringList{
            QString::number(player->getId()),
            fullName,
            QString::number(c),
            QString::number(r),
            QString::number(b),
            QString::number(player->getWins()),
            QString::number(player->getDraws()),
            QString::number(player->getLosses())
        };
        row.values = QVector<QVariant>{
            player->getId(),
            fullName,
            c,
            r,
            b,
            player->getWins(),
            player->getDraws(),
            player->getLosses()
        };
        rows.push_back(row);
    }

    playersTab.model->resetRows(playerHeaders(), rows);
    configureFixedTable(playersTab.view, {65, 280, 105, 105, 105, 65, 65, 65});
}

void addPlayer(MainWindow &window, chessClub &club)
{
    AddPlayerDialog dialog(&window);
    prepareSpinAndEditWidgets(&dialog);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    try {
        const int id = club.nextPlayerId();
        club.addPlayer(std::make_shared<Player>(
            id,
            Player::PlayerName{
                dialog.firstName().toStdString(),
                dialog.lastName().toStdString(),
                dialog.middleName().toStdString()
            },
            Ratings(dialog.classical(), dialog.rapid(), dialog.blitz()),
            Player::MatchRecord{}));

        window.logAction(QStringLiteral("добавлен игрок ID=%1").arg(id));
        window.autoPersist();
        window.refreshAll();
        window.statusBar()->showMessage(QStringLiteral("Игрок добавлен, ID %1").arg(id), 4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(&window, QStringLiteral("Ошибка"), e.what());
    }
}

void showPlayerHistory(MainWindow &window, const chessClub &club, int id)
{
    if (id < 0) {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Выберите игрока в таблице."));
        return;
    }

    auto player = club.findPlayerById(id);
    if (!player) {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Игрок не найден."));
        return;
    }

    const auto matches = ClubAnalytics::matchesOfPlayer(club, id);

    QDialog dialog(&window);
    dialog.setWindowTitle(QStringLiteral("Игрок: %1").arg(QString::fromStdString(player->getFullName())));
    dialog.resize(920, 520);

    auto *mainLayout = makeOwned<QVBoxLayout>(&dialog);
    auto *summaryLabel = makeOwned<QLabel>(&dialog);
    summaryLabel->setText(
        QStringLiteral("<b>%1</b> (ID %2) · Рейтинги: классика %3 / рапид %4 / блиц %5 · В/Н/П: <b>%6 / %7 / %8</b> · Партий: %9")
            .arg(QString::fromStdString(player->getFullName()))
            .arg(id)
            .arg(player->getRatings().getClassical())
            .arg(player->getRatings().getRapid())
            .arg(player->getRatings().getBlitz())
            .arg(player->getWins())
            .arg(player->getDraws())
            .arg(player->getLosses())
            .arg(matches.size()));
    mainLayout->addWidget(summaryLabel);

    auto *subTabs = makeOwned<QTabWidget>(&dialog);
    mainLayout->addWidget(subTabs, 1);

    auto *historyPage = makeOwned<QWidget>(subTabs);
    auto *historyLayout = makeOwned<QVBoxLayout>(historyPage);
    auto *matchesTable = makeOwned<QTableWidget>(historyPage);
    matchesTable->setColumnCount(6);
    matchesTable->setHorizontalHeaderLabels({
        QStringLiteral("Дата"), QStringLiteral("Цвет"), QStringLiteral("Соперник"),
        QStringLiteral("Результат"), QStringLiteral("Причина"), QStringLiteral("Турнир")
    });
    matchesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    matchesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    matchesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    matchesTable->verticalHeader()->setVisible(false);

    populatePlayerHistoryTable(matchesTable, club, id, matches);

    historyLayout->addWidget(matchesTable, 1);
    subTabs->addTab(historyPage, QStringLiteral("История матчей"));

    auto *profilePage = makeOwned<QWidget>(subTabs);
    auto *profileLayout = makeOwned<QVBoxLayout>(profilePage);
    auto *profileView = makeOwned<QTextEdit>(profilePage);
    profileView->setReadOnly(true);
    profileView->setPlainText(
        QStringLiteral("ФИО: %1\n"
                       "ID: %2\n"
                       "Рейтинг (классика / рапид / блиц): %3 / %4 / %5\n"
                       "Статистика в профиле (В / Н / П): %6 / %7 / %8\n"
                       "Всего партий в базе: %9")
            .arg(QString::fromStdString(player->getFullName()))
            .arg(id)
            .arg(player->getRatings().getClassical())
            .arg(player->getRatings().getRapid())
            .arg(player->getRatings().getBlitz())
            .arg(player->getWins())
            .arg(player->getDraws())
            .arg(player->getLosses())
            .arg(matches.size()));
    profileLayout->addWidget(profileView, 1);
    subTabs->addTab(profilePage, QStringLiteral("Профиль"));

    auto *closeRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    closeRow->addStretch();
    closeRow->addWidget(closeBtn);
    mainLayout->addLayout(closeRow);
    QObject::connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void deletePlayer(MainWindow &window, chessClub &club, int id)
{
    if (id < 0) {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Выберите игрока в таблице."));
        return;
    }

    if (!askPlayerDeleteConfirm(&window, id)) {
        return;
    }

    auto player = club.findPlayerById(id);
    if (club.removePlayer(id)) {
        const bool movedToArchive = player && player->isArchived();
        window.logAction(movedToArchive
            ? QStringLiteral("игрок ID=%1 перемещён в архив").arg(id)
            : QStringLiteral("удалён игрок ID=%1").arg(id));
        window.autoPersist();
        window.refreshAll();
        window.statusBar()->showMessage(
            movedToArchive ? QStringLiteral("Перемещено в архив.") : QStringLiteral("Удалено."), 4000);
    } else {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Игрок не найден."));
    }
}

}