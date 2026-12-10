#include "gamedialog.h"

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#include "chessClub.h"
#include "chessboardwidget.h"
#include "chessgame.h"
#include "clubMatchService.h"
#include "exceptions/exception.h"
#include "gameDialogHelpers.h"
#include "match.h"
#include "matchResult.h"

namespace {

using game_dialog_helpers::buildReplayGame;
using game_dialog_helpers::controlLabel;
using game_dialog_helpers::formatSeconds;
using game_dialog_helpers::initialSecondsForControl;
using game_dialog_helpers::lastMoveSquares;
using game_dialog_helpers::squareIndex;
using game_dialog_helpers::squareName;

template <typename T, typename Parent, typename... Args>
T *makeOwned(Parent *parent, Args &&...args)
{
    auto ptr = std::make_unique<T>(std::forward<Args>(args)..., parent);
    return ptr.release();
}

template <typename T, typename... Args>
T *makeLayout(Args &&...args)
{
    auto ptr = std::make_unique<T>(std::forward<Args>(args)...);
    return ptr.release();
}

QString promotionCodeForChoice(const QString &choice)
{
    if (choice == QStringLiteral("Ферзь")) {
        return QStringLiteral("q");
    }
    if (choice == QStringLiteral("Ладья")) {
        return QStringLiteral("r");
    }
    if (choice == QStringLiteral("Слон")) {
        return QStringLiteral("b");
    }
    return QStringLiteral("n");
}

} // namespace

GameDialog::GameDialog(chessClub *club,
                       int matchId,
                       Tournament::TimeControl timeControl,
                       QWidget *parent,
                       bool readOnly)
    : QDialog(parent)
    , _club(club)
    , _matchId(matchId)
    , _timeControl(timeControl)
{
    const auto match = _club ? _club->findMatchById(_matchId) : nullptr;
    _game = match ? match->game() : nullptr;
    _editable = !readOnly && match && _game && !match->getResult().isPlayed();
    _ply = _game ? static_cast<int>(_game->history().size()) : 0;

    const int initSec = initialSecondsForControl(_timeControl);
    _clock.whiteSec = initSec;
    _clock.blackSec = initSec;

    setWindowTitle(QStringLiteral("Партия #%1 · %2").arg(matchId).arg(controlLabel(_timeControl)));
    resize(1140, 790);

    buildDialogUi();
    refresh();
    syncClockTimer();
}

GameDialog::~GameDialog()
{
    if (_clock.clockTimer) {
        _clock.clockTimer->stop();
    }
    stopAutoPlay();
}

void GameDialog::buildDialogUi()
{
    setStyleSheet(QStringLiteral(R"(
QDialog { background-color: #2e303a; }
QPushButton {
    background-color: #9f7e9e;
    color: #f7f6fb;
    font-weight: 600;
    font-size: 13px;
    border: 1px solid #b594b4;
    border-radius: 12px;
    padding: 10px 18px;
    min-height: 20px;
}
QPushButton:hover {
    background-color: #b895b7;
    border-color: #d2b2d1;
}
QPushButton:pressed {
    background-color: #846583;
}
QPushButton:disabled {
    background-color: #3d404e;
    border-color: #4b4e60;
    color: #9194a6;
}
QComboBox {
    background-color: #383b48;
    color: #f2f1f7;
    border: 1px solid #585c70;
    border-radius: 10px;
    padding: 7px 11px;
    min-height: 20px;
}
QListWidget {
    background-color: #383b48;
    color: #f2f1f7;
    border: 1px solid #525669;
    border-radius: 10px;
    padding: 6px;
}
QLabel { color: #f2f1f7; }
QMenuBar { background-color: #383b48; color: #f2f1f7; }
QMenuBar::item:selected { background-color: #9f7e9e; color: #ffffff; }
QMenu { background-color: #383b48; color: #f2f1f7; border: 1px solid #525669; }
QMenu::item:selected { background-color: #9f7e9e; color: #ffffff; }
)"));

    auto *menuBar = makeOwned<QMenuBar>(this);
    auto *viewMenu = menuBar->addMenu(QStringLiteral("Вид"));
    auto *group = makeOwned<QActionGroup>(this);
    group->setExclusive(true);

    _ui.whiteAction = viewMenu->addAction(QStringLiteral("Белые снизу"));
    _ui.whiteAction->setCheckable(true);
    _ui.whiteAction->setChecked(true);
    group->addAction(_ui.whiteAction);

    _ui.blackAction = viewMenu->addAction(QStringLiteral("Чёрные снизу"));
    _ui.blackAction->setCheckable(true);
    group->addAction(_ui.blackAction);

    _ui.autoFlipAction = viewMenu->addAction(QStringLiteral("Переворачивать после хода"));
    _ui.autoFlipAction->setCheckable(true);
    group->addAction(_ui.autoFlipAction);

    connect(_ui.whiteAction, &QAction::triggered, this, [this]() { applyOrientationMode(OrientationMode::WhiteBottom); });
    connect(_ui.blackAction, &QAction::triggered, this, [this]() { applyOrientationMode(OrientationMode::BlackBottom); });
    connect(_ui.autoFlipAction, &QAction::triggered, this, [this]() { applyOrientationMode(OrientationMode::AutoFlip); });

    _ui.board = makeOwned<ChessBoardWidget>(this);
    _ui.moveList = makeOwned<QListWidget>(this);
    _ui.moveList->setMinimumWidth(260);

    _ui.whiteClock = makeOwned<QLabel>(this);
    _ui.blackClock = makeOwned<QLabel>(this);

    auto *clocksRow = makeLayout<QHBoxLayout>();
    clocksRow->setSpacing(10);
    clocksRow->addWidget(_ui.whiteClock, 1);
    clocksRow->addWidget(_ui.blackClock, 1);

    _ui.status = makeOwned<QLabel>(this);
    _ui.status->setWordWrap(true);

    _controls.undo = makeOwned<QPushButton>(this, QStringLiteral("Отменить ход"));
    _controls.resign = makeOwned<QPushButton>(this, QStringLiteral("Сдаться"));
    _controls.draw = makeOwned<QPushButton>(this, QStringLiteral("Ничья"));
    auto *closeButton = makeOwned<QPushButton>(this, QStringLiteral("Закрыть"));

    _controls.start = makeOwned<QPushButton>(this, QStringLiteral("|<"));
    _controls.prev = makeOwned<QPushButton>(this, QStringLiteral("<"));
    _controls.next = makeOwned<QPushButton>(this, QStringLiteral(">"));
    _controls.end = makeOwned<QPushButton>(this, QStringLiteral(">|"));

    auto *navLayout = makeLayout<QHBoxLayout>();
    navLayout->setSpacing(8);
    navLayout->addWidget(_controls.start);
    navLayout->addWidget(_controls.prev);
    navLayout->addWidget(_controls.next);
    navLayout->addWidget(_controls.end);

    _controls.autoPlay = makeOwned<QPushButton>(this, QStringLiteral("Авто"));
    _controls.interval = makeOwned<QComboBox>(this);
    _controls.interval->addItem(QStringLiteral("0.5 сек"), 500);
    _controls.interval->addItem(QStringLiteral("1 сек"), 1000);
    _controls.interval->addItem(QStringLiteral("1.5 сек"), 1500);
    _controls.interval->addItem(QStringLiteral("2 сек"), 2000);
    _controls.interval->setCurrentIndex(1);

    auto *autoLayout = makeLayout<QHBoxLayout>();
    autoLayout->setSpacing(8);
    autoLayout->addWidget(_controls.autoPlay, 1);
    autoLayout->addWidget(makeOwned<QLabel>(this, QStringLiteral("Интервал:")));
    autoLayout->addWidget(_controls.interval);

    auto *right = makeLayout<QVBoxLayout>();
    right->setSpacing(10);
    right->addWidget(makeOwned<QLabel>(this, QStringLiteral("Контроль: %1").arg(controlLabel(_timeControl))));
    right->addLayout(clocksRow);
    right->addWidget(makeOwned<QLabel>(this, QStringLiteral("Ходы:")));
    right->addWidget(_ui.moveList, 1);
    right->addLayout(navLayout);
    right->addLayout(autoLayout);
    right->addWidget(_ui.status);
    right->addWidget(_controls.undo);
    right->addWidget(_controls.resign);
    right->addWidget(_controls.draw);
    right->addWidget(closeButton);

    auto *content = makeLayout<QHBoxLayout>();
    content->setSpacing(16);
    content->addWidget(_ui.board, 3);
    content->addLayout(right, 1);

    auto *root = makeLayout<QVBoxLayout>(this);
    root->setMenuBar(menuBar);
    root->addLayout(content);

    _clock.clockTimer = makeOwned<QTimer>(this);
    _clock.clockTimer->setInterval(1000);
    connect(_clock.clockTimer, &QTimer::timeout, this, &GameDialog::onClockTick);

    _clock.autoTimer = makeOwned<QTimer>(this);
    _clock.autoTimer->setInterval(_controls.interval->currentData().toInt());
    connect(_clock.autoTimer, &QTimer::timeout, this, &GameDialog::onAutoPlayTick);

    connect(_ui.board, &ChessBoardWidget::squareClicked, this, &GameDialog::onSquareClicked);
    connect(_controls.undo, &QPushButton::clicked, this, &GameDialog::undoMove);
    connect(_controls.resign, &QPushButton::clicked, this, &GameDialog::resign);
    connect(_controls.draw, &QPushButton::clicked, this, &GameDialog::drawAgree);
    connect(closeButton, &QPushButton::clicked, this, &GameDialog::close);

    connect(_controls.start, &QPushButton::clicked, this, [this]() { jumpToPly(false); });
    connect(_controls.prev, &QPushButton::clicked, this, [this]() { stepPly(-1); });
    connect(_controls.next, &QPushButton::clicked, this, [this]() { stepPly(1); });
    connect(_controls.end, &QPushButton::clicked, this, [this]() { jumpToPly(true); });
    connect(_controls.autoPlay, &QPushButton::clicked, this, &GameDialog::toggleAutoPlay);
    connect(_controls.interval, &QComboBox::currentIndexChanged, this, &GameDialog::onAutoIntervalChanged);
    connect(_ui.moveList, &QListWidget::currentRowChanged, this, &GameDialog::onMoveActivated);
}

bool GameDialog::hasUnfinishedProgress() const
{
    if (!_editable || !_game || _game->isOver()) {
        return false;
    }
    return !_game->history().empty();
}

bool GameDialog::confirmDiscardProgress()
{
    if (!hasUnfinishedProgress()) {
        return true;
    }

    const bool wasRunning = _clock.clockTimer && _clock.clockTimer->isActive();
    if (wasRunning) {
        _clock.clockTimer->stop();
    }

    if (const QMessageBox::StandardButton answer = QMessageBox::question(
            this,
            QStringLiteral("Незавершённая партия"),
            QStringLiteral("Партия не завершена. При выходе текущий прогресс будет сброшен.\nВыйти из партии?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        answer != QMessageBox::Yes) {
        if (wasRunning && _clock.clockTimer) {
            _clock.clockTimer->start();
        }
        return false;
    }

    _game->reset();
    _ply = 0;
    clearSelection();
    return true;
}

void GameDialog::closeEvent(QCloseEvent *event)
{
    if (!event) {
        return;
    }
    if (!confirmDiscardProgress()) {
        event->ignore();
        return;
    }
    stopAutoPlay();
    if (_clock.clockTimer) {
        _clock.clockTimer->stop();
    }
    QDialog::closeEvent(event);
}

void GameDialog::stopAutoPlay()
{
    _clock.autoPlaying = false;
    if (_clock.autoTimer && _clock.autoTimer->isActive()) {
        _clock.autoTimer->stop();
    }
    if (_controls.autoPlay) {
        _controls.autoPlay->setText(QStringLiteral("Авто"));
    }
}

void GameDialog::toggleAutoPlay()
{
    if (_editable || !_game) {
        return;
    }

    if (_clock.autoPlaying) {
        stopAutoPlay();
        return;
    }

    const auto total = static_cast<int>(_game->history().size());
    if (total == 0) {
        return;
    }

    if (_ply >= total) {
        _ply = 0;
        refresh();
    }

    _clock.autoPlaying = true;
    _controls.autoPlay->setText(QStringLiteral("Пауза"));
    if (_clock.autoTimer) {
        _clock.autoTimer->setInterval(_controls.interval ? _controls.interval->currentData().toInt() : 1000);
        _clock.autoTimer->start();
    }
}

void GameDialog::onAutoPlayTick()
{
    if (_editable || !_game || !_clock.autoPlaying) {
        stopAutoPlay();
        return;
    }

    const auto total = static_cast<int>(_game->history().size());
    if (_ply < total) {
        ++_ply;
        refresh();
    }

    if (_ply >= total) {
        stopAutoPlay();
    }
}

void GameDialog::onAutoIntervalChanged([[maybe_unused]] int index)
{
    if (!_controls.interval || !_clock.autoTimer) {
        return;
    }
    if (const int ms = _controls.interval->currentData().toInt(); ms > 0) {
        _clock.autoTimer->setInterval(ms);
    }
}

void GameDialog::updateClocks()
{
    if (!_ui.whiteClock || !_ui.blackClock) {
        return;
    }

    const bool showClocks = _editable;
    _ui.whiteClock->setVisible(showClocks);
    _ui.blackClock->setVisible(showClocks);
    if (!showClocks) {
        return;
    }

    const bool activeWhite = !_clock.flagged && _game && !_game->isOver() && _game->whiteToMove();
    const bool activeBlack = !_clock.flagged && _game && !_game->isOver() && !_game->whiteToMove();

    _ui.whiteClock->setText(QStringLiteral("Белые: %1").arg(formatSeconds(_clock.whiteSec)));
    _ui.blackClock->setText(QStringLiteral("Чёрные: %1").arg(formatSeconds(_clock.blackSec)));

    const QString activeStyle = QStringLiteral(
        "background-color: #464259; border: 2px solid #d2b2d1; border-radius: 10px; "
        "padding: 8px 10px; font-weight: 700; font-size: 14px; color: #ffffff;");
    const QString idleStyle = QStringLiteral(
        "background-color: #383b48; border: 1px solid #525669; border-radius: 10px; "
        "padding: 8px 10px; font-weight: 600; font-size: 14px; color: #d6d4e2;");

    _ui.whiteClock->setStyleSheet(activeWhite ? activeStyle : idleStyle);
    _ui.blackClock->setStyleSheet(activeBlack ? activeStyle : idleStyle);
}

void GameDialog::syncClockTimer()
{
    if (!_clock.clockTimer) {
        return;
    }
    const bool shouldRun = _editable && !_clock.flagged && _game && !_game->isOver();
    if (shouldRun && !_clock.clockTimer->isActive()) {
        _clock.clockTimer->start();
    } else if (!shouldRun && _clock.clockTimer->isActive()) {
        _clock.clockTimer->stop();
    }
}

void GameDialog::onClockTick()
{
    if (!_editable || _clock.flagged || !_game || _game->isOver()) {
        syncClockTimer();
        return;
    }

    if (_game->whiteToMove()) {
        _clock.whiteSec = std::max(0, _clock.whiteSec - 1);
    } else {
        _clock.blackSec = std::max(0, _clock.blackSec - 1);
    }

    updateClocks();

    if (_clock.whiteSec > 0 && _clock.blackSec > 0) {
        return;
    }

    _clock.flagged = true;
    syncClockTimer();

    const bool whiteTimedOut = (_clock.whiteSec <= 0);
    if (_club) {
        _club->matchesService().flagMatchByTimeout(_matchId, whiteTimedOut);
    }
    _editable = false;
    clearSelection();
    refresh();

    QMessageBox::information(
        this,
        QStringLiteral("Время вышло"),
        whiteTimedOut
            ? QStringLiteral("У белых закончилось время. Победа чёрных (время).")
            : QStringLiteral("У чёрных закончилось время. Победа белых (время)."));
}

void GameDialog::syncBoardOrientation()
{
    using enum OrientationMode;
    switch (_orientationMode) {
    case WhiteBottom:
        _flipped = false;
        break;
    case BlackBottom:
        _flipped = true;
        break;
    case AutoFlip:
        if (_editable && _game && !_game->isOver()) {
            _flipped = !_game->whiteToMove();
        } else if (!_editable) {
            _flipped = (_ply % 2) != 0;
        } else {
            _flipped = false;
        }
        break;
    }

    if (_ui.whiteAction && _ui.blackAction && _ui.autoFlipAction) {
        const QSignalBlocker b1(_ui.whiteAction);
        const QSignalBlocker b2(_ui.blackAction);
        const QSignalBlocker b3(_ui.autoFlipAction);
        _ui.whiteAction->setChecked(_orientationMode == WhiteBottom);
        _ui.blackAction->setChecked(_orientationMode == BlackBottom);
        _ui.autoFlipAction->setChecked(_orientationMode == AutoFlip);
    }

    _ui.board->setFlipped(_flipped);
}

void GameDialog::updateBoardState(const std::vector<std::string> &history)
{
    _ui.board->setSelectedSquare(_selected);
    _ui.board->setLegalTargets(_targets);

    const auto [fromSq, toSq] = lastMoveSquares(history, _ply);
    _ui.board->setLastMove(fromSq, toSq);

    _ui.board->setCheckSquare(_viewGame && _viewGame->inCheck()
                                  ? _viewGame->kingSquare(_viewGame->whiteToMove())
                                  : -1);
}

void GameDialog::updateMoveList(const std::vector<std::string> &history)
{
    const QSignalBlocker blocker(_ui.moveList);
    _ui.moveList->clear();
    for (size_t i = 0; i < history.size(); ++i) {
        _ui.moveList->addItem(QStringLiteral("%1. %2").arg(i + 1).arg(QString::fromStdString(history[i])));
    }
    if (!_editable && _ply > 0) {
        _ui.moveList->setCurrentRow(_ply - 1);
    } else if (_editable) {
        _ui.moveList->scrollToBottom();
    }
}

void GameDialog::updateStatusLabel(const std::vector<std::string> &history)
{
    const auto match = _club ? _club->findMatchById(_matchId) : nullptr;
    if (match && match->getResult().isPlayed()) {
        _editable = false;
    }

    if (!_editable) {
        QString result;
        if (match && match->getResult().isPlayed()) {
            result = QStringLiteral(" · результат: %1")
                         .arg(QString::fromStdString(match->getResult().toDetailedString()));
        }
        const QString autoTag = _clock.autoPlaying ? QStringLiteral(" · автопросмотр") : QString();
        _ui.status->setText(QStringLiteral("Просмотр: ход %1 из %2%3%4")
                                .arg(_ply)
                                .arg(history.size())
                                .arg(result)
                                .arg(autoTag));
        return;
    }

    if (_game->isOver()) {
        QString resultText = QStringLiteral("Партия окончена.");
        if (match && match->getResult().isPlayed()) {
            resultText = QStringLiteral("Партия окончена: %1.")
                             .arg(QString::fromStdString(match->getResult().toDetailedString()));
        }
        _ui.status->setText(resultText);
        return;
    }

    QString text = _game->whiteToMove() ? QStringLiteral("Ход белых.") : QStringLiteral("Ход чёрных.");
    if (_game->inCheck()) {
        text += QStringLiteral(" Шах!");
    }
    _ui.status->setText(text);
}

void GameDialog::refresh()
{
    if (!_game) {
        _ui.status->setText(QStringLiteral("У этой партии нет истории ходов."));
        updateClocks();
        syncClockTimer();
        return;
    }

    const auto &history = _game->history();
    if (_editable) {
        _ply = static_cast<int>(history.size());
    }
    _ply = std::clamp(_ply, 0, static_cast<int>(history.size()));

    _viewGame = _editable ? _game : buildReplayGame(*_game, _ply);
    _ui.board->setGame(_viewGame.get());

    syncBoardOrientation();
    updateBoardState(history);
    updateMoveList(history);
    updateStatusLabel(history);

    const bool canAct = _editable && !_game->isOver();
    _controls.undo->setEnabled(canAct && !history.empty());
    _controls.resign->setEnabled(canAct);
    _controls.draw->setEnabled(canAct);

    updateClocks();
    syncClockTimer();
    updateNavigation();
}

void GameDialog::updateNavigation()
{
    if (!_game) {
        return;
    }

    const auto total = static_cast<int>(_game->history().size());
    const bool reviewButtons = !_editable;

    _controls.start->setEnabled(reviewButtons && _ply > 0);
    _controls.prev->setEnabled(reviewButtons && _ply > 0);
    _controls.next->setEnabled(reviewButtons && _ply < total);
    _controls.end->setEnabled(reviewButtons && _ply < total);

    _controls.start->setVisible(reviewButtons);
    _controls.prev->setVisible(reviewButtons);
    _controls.next->setVisible(reviewButtons);
    _controls.end->setVisible(reviewButtons);

    _controls.autoPlay->setVisible(reviewButtons);
    _controls.interval->setVisible(reviewButtons);
    _controls.autoPlay->setEnabled(reviewButtons && total > 0);
    _controls.interval->setEnabled(reviewButtons);
}

void GameDialog::clearSelection()
{
    _selected = -1;
    _targets.clear();
}

QString GameDialog::askPromotion()
{
    const bool wasRunning = _clock.clockTimer && _clock.clockTimer->isActive();
    if (wasRunning) {
        _clock.clockTimer->stop();
    }

    const QStringList options{
        QStringLiteral("Ферзь"), QStringLiteral("Ладья"),
        QStringLiteral("Слон"), QStringLiteral("Конь")
    };
    bool ok = false;
    const QString choice = QInputDialog::getItem(this, QStringLiteral("Превращение"),
                                                 QStringLiteral("Выберите фигуру:"), options, 0, false, &ok);

    if (wasRunning && _clock.clockTimer) {
        _clock.clockTimer->start();
    }

    return ok ? promotionCodeForChoice(choice) : QString();
}

QString GameDialog::findUciMove(int targetSquare) const
{
    const QString from = squareName(_selected);
    const QString to = squareName(targetSquare);

    for (const auto &candidate : _game->legalMoves()) {
        if (const QString text = QString::fromStdString(candidate); text.startsWith(from + to)) {
            return text;
        }
    }
    return QString();
}

void GameDialog::handleTargetClick(int square)
{
    if (QString uci = findUciMove(square); !uci.isEmpty()) {
        if (uci.size() == 5) {
            const QString promotion = askPromotion();
            if (promotion.isEmpty()) {
                clearSelection();
                refresh();
                return;
            }
            uci = uci.left(4) + promotion;
        }

        try {
            if (_club) {
                _club->matchesService().playMove(_matchId, uci.toStdString());
            }
        } catch (const ChessException &e) {
            QMessageBox::warning(this, QStringLiteral("Ход"), e.what());
        }
    }

    clearSelection();
    refresh();
}

void GameDialog::selectPieceAt(int square)
{
    const char piece = _game->pieceAt(square);
    if (const bool whitePiece = piece >= 'A' && piece <= 'Z';
        piece == '.' || whitePiece != _game->whiteToMove()) {
        clearSelection();
        return;
    }

    _selected = square;
    _targets.clear();

    const QString from = squareName(square);
    for (const auto &candidate : _game->legalMoves()) {
        if (const QString text = QString::fromStdString(candidate); text.startsWith(from)) {
            _targets.insert(squareIndex(text.mid(2, 2)));
        }
    }
}

void GameDialog::onSquareClicked(int square)
{
    if (!_editable || !_game || _game->isOver()) {
        return;
    }

    if (_selected >= 0 && _targets.contains(square)) {
        handleTargetClick(square);
        return;
    }

    selectPieceAt(square);
    refresh();
}

void GameDialog::undoMove()
{
    if (_club && _club->matchesService().undoMove(_matchId)) {
        clearSelection();
        refresh();
    }
}

void GameDialog::resign()
{
    if (!_game) {
        return;
    }

    const bool wasRunning = _clock.clockTimer && _clock.clockTimer->isActive();
    if (wasRunning) {
        _clock.clockTimer->stop();
    }

    const bool whiteResigns = _game->whiteToMove();
    if (const QString who = whiteResigns ? QStringLiteral("белые") : QStringLiteral("чёрные");
        QMessageBox::question(this, QStringLiteral("Сдача"),
                              QStringLiteral("Сдать партию (%1)?\nЭто зачтётся как поражение.").arg(who))
        != QMessageBox::Yes) {
        if (wasRunning && _clock.clockTimer) {
            _clock.clockTimer->start();
        }
        return;
    }

    if (_club) {
        _club->matchesService().resignMatch(_matchId, whiteResigns);
    }
    clearSelection();
    refresh();
}

void GameDialog::drawAgree()
{
    const bool wasRunning = _clock.clockTimer && _clock.clockTimer->isActive();
    if (wasRunning) {
        _clock.clockTimer->stop();
    }

    if (QMessageBox::question(this, QStringLiteral("Ничья"),
                              QStringLiteral("Зафиксировать ничью по согласию?"))
        != QMessageBox::Yes) {
        if (wasRunning && _clock.clockTimer) {
            _clock.clockTimer->start();
        }
        return;
    }

    if (_club) {
        _club->matchesService().agreeDraw(_matchId);
    }
    clearSelection();
    refresh();
}

void GameDialog::stepPly(int delta)
{
    stopAutoPlay();
    if (!_game) {
        return;
    }
    const int total = static_cast<int>(_game->history().size());
    const int nextPly = std::clamp(_ply + delta, 0, total);
    if (nextPly != _ply) {
        _ply = nextPly;
        refresh();
    }
}

void GameDialog::jumpToPly(bool toEndPos)
{
    stopAutoPlay();
    if (!_game) {
        return;
    }
    _ply = toEndPos ? static_cast<int>(_game->history().size()) : 0;
    refresh();
}

void GameDialog::onMoveActivated(int row)
{
    if (_editable || !_game || row < 0) {
        return;
    }

    stopAutoPlay();
    _ply = row + 1;
    refresh();
}

void GameDialog::applyOrientationMode(OrientationMode mode)
{
    _orientationMode = mode;
    syncBoardOrientation();
}