#pragma once

#include <QObject>

#include <memory>

class ChessGame;
class QComboBox;
class QPushButton;
class QTimer;

class GameReplayController : public QObject
{
    Q_OBJECT

public:
    struct Widgets {
        QPushButton *start = nullptr;
        QPushButton *prev = nullptr;
        QPushButton *next = nullptr;
        QPushButton *end = nullptr;
        QPushButton *autoPlay = nullptr;
        QComboBox *interval = nullptr;
    };

    explicit GameReplayController(QObject *parent = nullptr);
    ~GameReplayController() override;

    void setWidgets(const Widgets &widgets);
    void setState(std::shared_ptr<ChessGame> game, int ply, bool editable);

    int ply() const noexcept { return _ply; }
    void setPly(int ply) noexcept { _ply = ply; }
    bool isAutoPlaying() const noexcept { return _autoPlaying; }

    void stopAutoPlay();
    void toggleAutoPlay();
    void stepPly(int delta);
    void jumpToPly(bool toEndPos);
    void onAutoIntervalChanged(int index);
    void updateNavigation();

signals:
    void stateChanged();

private slots:
    void onAutoPlayTick();

private:
    Widgets _widgets;
    QTimer *_autoTimer = nullptr;
    std::shared_ptr<ChessGame> _game;
    int _ply = 0;
    bool _editable = false;
    bool _autoPlaying = false;
};