#pragma once

#include <QDialog>
#include <QSet>
#include <QString>

#include <memory>

#include "tournament.h"

class ChessClub;
class ChessBoardWidget;
class ChessGame;
class QAction;
class QCloseEvent;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTimer;

class GameDialog : public QDialog
{
    Q_OBJECT

public:
    enum class OrientationMode {
        WhiteBottom,
        BlackBottom,
        AutoFlip
    };

    GameDialog(ChessClub *club,
               int matchId,
               Tournament::TimeControl timeControl = Tournament::TimeControl::Rapid,
               QWidget *parent = nullptr,
               bool readOnly = false);
    ~GameDialog() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onSquareClicked(int square);
    void undoMove();
    void resign();
    void drawAgree();
    void onClockTick();

    void toStart();
    void stepBack();
    void stepForward();
    void toEnd();
    void toggleAutoPlay();
    void onAutoPlayTick();
    void onAutoIntervalChanged([[maybe_unused]] int index);

    void onMoveActivated(int row);
    void setWhiteBottomMode();
    void setBlackBottomMode();
    void setAutoFlipMode();

private:
    static int initialSecondsForControl(Tournament::TimeControl control);
    static QString formatSeconds(int seconds);

    bool hasUnfinishedProgress() const;
    bool confirmDiscardProgress();
    void rebuildView();
    void syncBoardOrientation();
    void refresh();
    void updateBoardState(const std::vector<std::string> &history);
    void updateMoveList(const std::vector<std::string> &history);
    void updateStatusLabel(const std::vector<std::string> &history);
    void updateActionButtons(const std::vector<std::string> &history);
    void updateClocks();
    void syncClockTimer();
    void stopAutoPlay();
    void clearSelection();
    QString askPromotion();
    QString findUciMove(int targetSquare) const;
    void handleTargetClick(int square);
    void selectPieceAt(int square);
    void updateNavigation();

    ChessClub *_club = nullptr;
    int _matchId = -1;
    Tournament::TimeControl _timeControl = Tournament::TimeControl::Rapid;
    bool _editable = false;
    bool _flipped = false;
    OrientationMode _orientationMode = OrientationMode::WhiteBottom;
    int _ply = 0;

    int _whiteSecondsLeft = 600;
    int _blackSecondsLeft = 600;
    bool _flagged = false;
    QTimer *_clockTimer = nullptr;

    QTimer *_autoPlayTimer = nullptr;
    bool _autoPlaying = false;

    std::shared_ptr<ChessGame> _game;
    std::shared_ptr<ChessGame> _viewGame;

    QAction *_whiteAction = nullptr;
    QAction *_blackAction = nullptr;
    QAction *_autoFlipAction = nullptr;

    ChessBoardWidget *_board = nullptr;
    QListWidget *_moveList = nullptr;
    QLabel *_whiteClockLabel = nullptr;
    QLabel *_blackClockLabel = nullptr;
    QLabel *_status = nullptr;
    QPushButton *_undoButton = nullptr;
    QPushButton *_resignButton = nullptr;
    QPushButton *_drawButton = nullptr;
    QPushButton *_startButton = nullptr;
    QPushButton *_prevButton = nullptr;
    QPushButton *_nextButton = nullptr;
    QPushButton *_endButton = nullptr;
    QPushButton *_autoPlayButton = nullptr;
    QComboBox *_intervalCombo = nullptr;

    int _selected = -1;
    QSet<int> _targets;
};