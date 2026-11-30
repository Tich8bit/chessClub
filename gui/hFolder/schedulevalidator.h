#ifndef SCHEDULEVALIDATOR_H
#define SCHEDULEVALIDATOR_H

#include <QString>
#include <QVector>
#include <ctime>
#include <memory>
#include <string>

class ChessClub;

enum class ScheduleEventKind {
    Match,
    Training
};

struct ScheduleSlot {
    ScheduleEventKind kind = ScheduleEventKind::Match;
    int eventId = -1;
    std::time_t start = 0;
    std::time_t end = 0;
    QVector<int> memberIds;
    QString label;
};

struct ScheduleConflict {
    bool hasConflict = false;
    int memberId = -1;
    QString memberName;
    int conflictingEventId = -1;
    ScheduleEventKind conflictingKind = ScheduleEventKind::Match;
    QString conflictingEventLabel;
    QString reason;
};

class ScheduleValidator {
public:
    static bool intervalsOverlap(std::time_t aStart, std::time_t aEnd,
                                std::time_t bStart, std::time_t bEnd);

    static QVector<ScheduleSlot> collectActiveSlots(const ChessClub &club);

    static ScheduleConflict findConflict(const ChessClub &club,
                                         const ScheduleSlot &candidate,
                                         const QVector<ScheduleSlot> *precollectedSlots = nullptr);

    static QVector<ScheduleConflict> findAllConflictsInClub(const ChessClub &club);
};

#endif // SCHEDULEVALIDATOR_H