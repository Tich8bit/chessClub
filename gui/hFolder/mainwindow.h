#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDate>
#include <QMainWindow>
#include <QSet>
#include <QString>
#include <QStringList>
#include <memory>

#include "tournament.h"

class ChessTableModel;
class chessClub;
class QCloseEvent;
class QComboBox;
class QLineEdit;
class QScrollArea;
class QSortFilterProxyModel;
class QTableView;
class QTabWidget;
class QWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const QString &clubName, QWidget *parent = nullptr);
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    static int startupChoice();
    void applyStartup(int mode);
    void saveAndExit();
    void openTournamentMatch(QWidget *parent, int tournamentId, int matchId);
    void openStandaloneMatch(int matchId, Tournament::TimeControl control);
    void openArchiveDialog();
    void refreshAll();
    void markDirty();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void addPlayer();
    void showPlayerHistory();
    void showPlayerHistoryForId(int id);
    void deletePlayer();
    void addTournament();
    void finishTournament();
    void deleteTournament();
    void enrollPlayer();
    void enrollPlayerForId(int tournamentId);
    void showTournamentInfo();
    void addMatch();
    void playMatch();
    void deleteMatch();
    void saveMatchProtocolAction();
    void viewMatchProtocolAction();
    void makeReport();
    void viewLog();

private:
    struct Tab {
        ChessTableModel *model = nullptr;
        QSortFilterProxyModel *proxy = nullptr;
        QTableView *view = nullptr;
        QLineEdit *filter = nullptr;
        QComboBox *statusFilter = nullptr;
    };

    void buildUi();
    QWidget *buildTableTab(Tab &tab, const QStringList &headers, bool withMatchStatusFilter = false);
    QWidget *buildCalendarTab();
    void refreshPlayers();
    void refreshTournaments();
    void refreshMatches();
    void refreshCalendar();
    void populateTournamentParticipantsFromMatches();
    void validateNoTimeConflictsInClubOrCrash() const;
    int selectedId(const Tab &tab) const;
    void autoPersist();
    void logAction(const QString &action);
    void message(const QString &text);
    void openTextFileDialog(const QString &title, const QString &path);
    bool isTournamentFinished(int tournamentId) const;
    QString tournamentStatusLabel(int tournamentId) const;

    std::unique_ptr<chessClub> _club;
    QTabWidget *_tabs = nullptr;
    Tab _playersTab;
    Tab _tournamentsTab;
    Tab _matchesTab;
    QWidget *_calendarPage = nullptr;
    QScrollArea *_calendarScroll = nullptr;
    QDate _calendarWeekStart;
    QSet<int> _finishedTournaments;
    bool _dirty = false;
    bool _exitingBySave = false;
};

#endif