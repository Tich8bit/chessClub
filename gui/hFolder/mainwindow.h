#pragma once

#include <QDate>
#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QSet>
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
    void openTrainingDetailsById(int trainingId);
    bool isTrainingMuted(int trainingId) const;
    void logAction(const QString &action);
    void autoPersist();
    void refreshAll();

private slots:
    void addPlayer();
    void showPlayerHistory();
    void showCoachInfo();
    void deletePlayer();

    void addCoach();
    void deleteCoach();

    void addTournament();
    void finishTournament();
    void deleteTournament();
    void enrollPlayer();
    void showTournamentInfo();

    void addTraining();
    void deleteTraining();
    void enrollTrainingPlayer();
    void finishTraining();
    void cancelTraining();
    void showTrainingDetails();

    void addMatch();
    void playMatch();
    void deleteMatch();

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
    void refreshCoaches();
    void refreshTournaments();
    void refreshTrainings();
    void refreshMatches();

    int selectedId(const Tab &tab) const;
    void message(const QString &text);
    void openTextFileDialog(const QString &title, const QString &path);
    void validateNoTimeConflictsInClubOrCrash() const;
    void populateTournamentParticipantsFromMatches();

    bool isTournamentFinished(int tournamentId) const;
    QString tournamentStatusLabel(int tournamentId) const;
    bool isTrainingCompleted(int trainingId) const;
    bool isTrainingCancelled(int trainingId) const;
    QString trainingStatusLabel(int trainingId) const;

    std::unique_ptr<ChessClub> _club;
    QTabWidget *_tabs = nullptr;
    Tab _playersTab;
    Tab _coachesTab;
    Tab _tournamentsTab;
    Tab _trainingsTab;
    Tab _matchesTab;

    QWidget *_calendarPage = nullptr;
    QScrollArea *_calendarScroll = nullptr;
    QDate _calendarWeekStart;

    QSet<int> _finishedTournaments;
    QSet<int> _completedTrainings;
    QSet<int> _cancelledTrainings;
};