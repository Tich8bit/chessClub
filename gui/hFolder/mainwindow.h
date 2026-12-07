#pragma once

#include <QCloseEvent>
#include <QDate>
#include <QMainWindow>
#include <QSet>
#include <QString>
#include <QStringList>
#include <memory>

#include "tournament.h"

class ChessClub;
class ChessTableModel;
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

    void openTournamentMatch(QWidget *parent, int tournamentId, int matchId);
    void openStandaloneMatch(int matchId, Tournament::TimeControl control);
    void logAction(const QString &action);
    void autoPersist();
    void refreshAll();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void saveAndExit();

    void addPlayer();
    void showPlayerHistory();
    void deletePlayer();

    void addTournament();
    void finishTournament();
    void deleteTournament();
    void enrollPlayer();
    void showTournamentInfo();

    void addMatch();
    void playMatch();
    void deleteMatch();
    void saveMatchProtocolAction();
    void viewMatchProtocolAction();

    void makeReport();
    void viewLog();
    void openArchiveDialog();

private:
    struct Tab {
        QTableView *view = nullptr;
        ChessTableModel *model = nullptr;
        QSortFilterProxyModel *proxy = nullptr;
        QLineEdit *filter = nullptr;
        QComboBox *statusFilter = nullptr;
    };

    void buildUi();
    QWidget *buildTableTab(Tab &tab, const QStringList &headers, bool withMatchStatusFilter = false);
    QWidget *buildCalendarTab();
    void refreshCalendar();

    void refreshPlayers();
    void refreshTournaments();
    void refreshMatches();

    void markDirty();

    int selectedId(const Tab &tab) const;
    void message(const QString &text);
    void openTextFileDialog(const QString &title, const QString &path);
    void validateNoTimeConflictsInClubOrCrash() const;
    void populateTournamentParticipantsFromMatches();

    bool isTournamentFinished(int tournamentId) const;
    QString tournamentStatusLabel(int tournamentId) const;

    std::unique_ptr<ChessClub> _club;
    bool _dirty = false;
    bool _exitingBySave = false;

    QTabWidget *_tabs = nullptr;
    Tab _playersTab;
    Tab _tournamentsTab;
    Tab _matchesTab;

    QWidget *_calendarPage = nullptr;
    QScrollArea *_calendarScroll = nullptr;
    QDate _calendarWeekStart;

    QSet<int> _finishedTournaments;
};
