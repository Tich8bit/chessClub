#include "gameDialogReplay.h"

#include <QComboBox>
#include <QPushButton>
#include <QTimer>

#include <algorithm>
#include <utility>

#include "chessgame.h"

GameReplayController::GameReplayController(QObject *parent)
    : QObject(parent)
    , _autoTimer(new QTimer(this))
{
    _autoTimer->setInterval(1000);
    connect(_autoTimer, &QTimer::timeout, this, &GameReplayController::onAutoPlayTick);
}

GameReplayController::~GameReplayController()
{
    stopAutoPlay();
}

void GameReplayController::setWidgets(const Widgets &widgets)
{
    _widgets = widgets;
    if (_autoTimer && _widgets.interval) {
        if (const int ms = _widgets.interval->currentData().toInt(); ms > 0) {
            _autoTimer->setInterval(ms);
        }
    }
}

void GameReplayController::setState(std::shared_ptr<ChessGame> game, int ply, bool editable)
{
    _game = std::move(game);
    _ply = ply;
    _editable = editable;
}

void GameReplayController::stopAutoPlay()
{
    _autoPlaying = false;
    if (_autoTimer && _autoTimer->isActive()) {
        _autoTimer->stop();
    }
    if (_widgets.autoPlay) {
        _widgets.autoPlay->setText(QStringLiteral("Авто"));
    }
}

void GameReplayController::toggleAutoPlay()
{
    if (_editable || !_game) {
        return;
    }

    if (_autoPlaying) {
        stopAutoPlay();
        emit stateChanged();
        return;
    }

    const auto total = static_cast<int>(_game->history().size());
    if (total == 0) {
        return;
    }

    if (_ply >= total) {
        _ply = 0;
    }

    _autoPlaying = true;
    if (_widgets.autoPlay) {
        _widgets.autoPlay->setText(QStringLiteral("Пауза"));
    }
    if (_autoTimer) {
        const int ms = _widgets.interval ? _widgets.interval->currentData().toInt() : 1000;
        _autoTimer->setInterval(ms > 0 ? ms : 1000);
        _autoTimer->start();
    }
    emit stateChanged();
}

void GameReplayController::onAutoPlayTick()
{
    if (_editable || !_game || !_autoPlaying) {
        stopAutoPlay();
        emit stateChanged();
        return;
    }

    const auto total = static_cast<int>(_game->history().size());
    if (_ply < total) {
        ++_ply;
    }

    if (_ply >= total) {
        stopAutoPlay();
    }

    emit stateChanged();
}

void GameReplayController::onAutoIntervalChanged([[maybe_unused]] int index)
{
    if (!_widgets.interval || !_autoTimer) {
        return;
    }
    if (const int ms = _widgets.interval->currentData().toInt(); ms > 0) {
        _autoTimer->setInterval(ms);
    }
}

void GameReplayController::stepPly(int delta)
{
    stopAutoPlay();
    if (!_game) {
        return;
    }
    const auto total = static_cast<int>(_game->history().size());
    const int nextPly = std::clamp(_ply + delta, 0, total);
    if (nextPly != _ply) {
        _ply = nextPly;
        emit stateChanged();
    }
}

void GameReplayController::jumpToPly(bool toEndPos)
{
    stopAutoPlay();
    if (!_game) {
        return;
    }
    _ply = toEndPos ? static_cast<int>(_game->history().size()) : 0;
    emit stateChanged();
}

void GameReplayController::updateNavigation()
{
    if (!_game || !_widgets.start || !_widgets.prev || !_widgets.next || !_widgets.end
        || !_widgets.autoPlay || !_widgets.interval) {
        return;
    }

    const auto total = static_cast<int>(_game->history().size());
    const bool reviewButtons = !_editable;

    _widgets.start->setEnabled(reviewButtons && _ply > 0);
    _widgets.prev->setEnabled(reviewButtons && _ply > 0);
    _widgets.next->setEnabled(reviewButtons && _ply < total);
    _widgets.end->setEnabled(reviewButtons && _ply < total);

    _widgets.start->setVisible(reviewButtons);
    _widgets.prev->setVisible(reviewButtons);
    _widgets.next->setVisible(reviewButtons);
    _widgets.end->setVisible(reviewButtons);

    _widgets.autoPlay->setVisible(reviewButtons);
    _widgets.interval->setVisible(reviewButtons);
    _widgets.autoPlay->setEnabled(reviewButtons && total > 0);
    _widgets.interval->setEnabled(reviewButtons);
}

#ifndef __INTELLISENSE__
#include "moc_gameDialogReplay.cpp"
#endif