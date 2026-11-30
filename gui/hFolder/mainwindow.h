#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDate>
#include <QMainWindow>
#include <QSet>
#include <QString>
#include <QStringList>
#include <memory>

class ChessClub;
class ChessTableModel;
class QComboBox;
class QLineEdit;
class QScrollArea;
class QSortFilterProxyModel;
class QTabWidget;
class QTableView;
class QWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const QString &clubName, QWidget *parent = nullptr);
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    static int startupChoice();
    void applyStartup(int mode);

private slots:
    void addPlayer();
    void showPlayerHistory();
    void deletePlayer();

    void addCoach();
    void showCoachInfo();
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
    void applyBlueTheme();

    void refreshAll();
    void refreshPlayers();
    void refreshCoaches();
    void refreshTournaments();
    void refreshTrainings();
    void refreshMatches();
    void refreshCalendar();
    void validateNoTimeConflictsInClubOrCrash() const;

    void openArchiveDialog();
    int selectedId(const Tab &tab) const;
    void logAction(const QString &action);
    void message(const QString &text);
    void autoPersist();
    void populateTournamentParticipantsFromMatches();
    void openTextFileDialog(const QString &title, const QString &path);
    void openTournamentMatch(QWidget *parent, int tournamentId, int matchId);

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

#endif // MAINWINDOW_H