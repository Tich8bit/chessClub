#pragma once

#include <QDialog>
#include <QSet>
#include <QString>

#include <memory>
#include <string>
#include <vector>

#include "tournament.h"

class chessClub;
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

    GameDialog(chessClub *club,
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

    void stepPly(int delta);
    void jumpToPly(bool toEndPos);
    void toggleAutoPlay();
    void onAutoPlayTick();
    void onAutoIntervalChanged([[maybe_unused]] int index);

    void onMoveActivated(int row);
    void applyOrientationMode(OrientationMode mode);

private:
    struct ClockState {
        int whiteSec = 600;
        int blackSec = 600;
        bool flagged = false;
        QTimer *clockTimer = nullptr;
        QTimer *autoTimer = nullptr;
        bool autoPlaying = false;
    };

    struct BoardUi {
        ChessBoardWidget *board = nullptr;
        QListWidget *moveList = nullptr;
        QLabel *whiteClock = nullptr;
        QLabel *blackClock = nullptr;
        QLabel *status = nullptr;
        QAction *whiteAction = nullptr;
        QAction *blackAction = nullptr;
        QAction *autoFlipAction = nullptr;
    };

    struct ControlsUi {
        QPushButton *undo = nullptr;
        QPushButton *resign = nullptr;
        QPushButton *draw = nullptr;
        QPushButton *start = nullptr;
        QPushButton *prev = nullptr;
        QPushButton *next = nullptr;
        QPushButton *end = nullptr;
        QPushButton *autoPlay = nullptr;
        QComboBox *interval = nullptr;
    };

    bool hasUnfinishedProgress() const;
    bool confirmDiscardProgress();
    void buildDialogUi();
    void syncBoardOrientation();
    void refresh();
    void updateBoardState(const std::vector<std::string> &history);
    void updateMoveList(const std::vector<std::string> &history);
    void updateStatusLabel(const std::vector<std::string> &history);
    void updateClocks();
    void syncClockTimer();
    void stopAutoPlay();
    void clearSelection();
    QString askPromotion();
    QString findUciMove(int targetSquare) const;
    void handleTargetClick(int square);
    void selectPieceAt(int square);
    void updateNavigation();

    chessClub *_club = nullptr;
    int _matchId = -1;
    Tournament::TimeControl _timeControl = Tournament::TimeControl::Rapid;
    bool _editable = false;
    bool _flipped = false;
    OrientationMode _orientationMode = OrientationMode::WhiteBottom;
    int _ply = 0;
    int _selected = -1;
    QSet<int> _targets;

    std::shared_ptr<ChessGame> _game;
    std::shared_ptr<ChessGame> _viewGame;

    ClockState _clock;
    BoardUi _ui;
    ControlsUi _controls;
};