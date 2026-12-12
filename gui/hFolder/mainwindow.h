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

struct MainWindowTab {
    ChessTableModel *model = nullptr;
    QSortFilterProxyModel *proxy = nullptr;
    QTableView *view = nullptr;
    QLineEdit *filter = nullptr;
    QComboBox *statusFilter = nullptr;
};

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
    bool restoreArchivedPlayer(int playerId);
    void refreshAll();
    void autoPersist();
    void logAction(const QString &action) const;
    const QSet<int> &formedTournaments() const { return _finishedTournaments; }

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    using Tab = MainWindowTab;

    void buildUi();
    QWidget *buildPlayersTabWidget();
    QWidget *buildTournamentsTabWidget();
    QWidget *buildMatchesTabWidget();
    QWidget *buildTableTab(Tab &tab, const QStringList &headers, bool withMatchStatusFilter = false);
    QWidget *buildCalendarTab();
    void refreshMatches();
    void refreshCalendar();
    void syncLoadedTournamentState();
    void populateTournamentParticipantsFromMatches() const;
    void validateNoTimeConflictsInClubOrCrash() const;
    int selectedId(const Tab &tab) const;
    void message(const QString &text);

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