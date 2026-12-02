#ifndef SCHEDULEVALIDATOR_H
#define SCHEDULEVALIDATOR_H

#include <QDate>
#include <QString>
#include <QTime>
#include <QVector>
#include <ctime>
#include <memory>
#include <string>

#include "tournament.h"

class ChessClub;
class TrainingSession;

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
    static std::time_t toLocalEpoch(int y, int m, int d, int hh, int mm, int ss = 0);
    static bool parseDateTimeString(const std::string &s, std::time_t &outStart, QDate &outDate, QTime &outTime);
    static bool parseTrainingSchedule(const TrainingSession &tr, std::time_t &outStart, std::time_t &outEnd,
                                      QDate *outDate = nullptr, QTime *outStartTime = nullptr, QTime *outEndTime = nullptr);
    static int estimatedMatchDurationMin(Tournament::TimeControl ctrl);

    static bool intervalsOverlap(std::time_t aStart, std::time_t aEnd,
                                std::time_t bStart, std::time_t bEnd);

    static QVector<ScheduleSlot> collectActiveSlots(const ChessClub &club);

    static ScheduleConflict findConflict(const ChessClub &club,
                                         const ScheduleSlot &candidate,
                                         const QVector<ScheduleSlot> *precollectedSlots = nullptr);

    static QVector<ScheduleConflict> findAllConflictsInClub(const ChessClub &club);
};

#endif // SCHEDULEVALIDATOR_H