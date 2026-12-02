#include "schedulevalidator.h"

#include <QDate>
#include <QTime>
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <memory>
#include <string>
#include <utility>

#include "chessClub.h"
#include "coach.h"
#include "match.h"
#include "member.h"
#include "player.h"
#include "tournament.h"
#include "trainingSession.h"

namespace {

QString resolveMemberName(const ChessClub &club, int memberId)
{
    if (auto member = club.findPlayerById(memberId)) {
        const QString fullName = QString::fromStdString(member->getFullName()).trimmed();
        if (!fullName.isEmpty()) {
            return fullName;
        }
    }
    return QString("ID %1").arg(memberId);
}

QString buildConflictReason(const ChessClub &club, int memberId, const ScheduleSlot &otherSlot)
{
    const QString name = resolveMemberName(club, memberId);
    const QString eventTitle = otherSlot.label.isEmpty()
        ? QString("событие #%1").arg(otherSlot.eventId)
        : otherSlot.label;
    return QString("Участник «%1» занят в это время (пересечение с событием «%2»).")
        .arg(name, eventTitle);
}

bool slotsShareMember(const QVector<int> &a, const QVector<int> &b, int &outSharedMemberId)
{
    for (int idA : a) {
        if (idA <= 0) {
            continue;
        }
        for (int idB : b) {
            if (idA == idB) {
                outSharedMemberId = idA;
                return true;
            }
        }
    }
    outSharedMemberId = -1;
    return false;
}

} // namespace

std::time_t ScheduleValidator::toLocalEpoch(int y, int m, int d, int hh, int mm, int ss)
{
    std::tm tmVal{};
    tmVal.tm_year = y - 1900;
    tmVal.tm_mon = m - 1;
    tmVal.tm_mday = d;
    tmVal.tm_hour = hh;
    tmVal.tm_min = mm;
    tmVal.tm_sec = ss;
    tmVal.tm_isdst = -1;
    return std::mktime(&tmVal);
}

bool ScheduleValidator::parseDateTimeString(const std::string &s, std::time_t &outStart, QDate &outDate, QTime &outTime)
{
    int d = 0, mo = 0, y = 0, hh = 0, mm = 0, ss = 0;
    if (std::sscanf(s.c_str(), "%d.%d.%d %d:%d:%d", &d, &mo, &y, &hh, &mm, &ss) >= 5) {
        outStart = toLocalEpoch(y, mo, d, hh, mm, 0);
        outDate = QDate(y, mo, d);
        outTime = QTime(hh, mm);
        return outDate.isValid() && outTime.isValid();
    }
    return false;
}

bool ScheduleValidator::parseTrainingSchedule(const TrainingSession &tr, std::time_t &outStart, std::time_t &outEnd,
                                              QDate *outDate, QTime *outStartTime, QTime *outEndTime)
{
    const QString topic = QString::fromStdString(std::string(tr.getTopic()));
    const int openIdx = topic.indexOf('[');
    const int closeIdx = openIdx >= 0 ? topic.indexOf(']', openIdx + 1) : -1;
    if (openIdx < 0 || closeIdx < 0) {
        return false;
    }

    const std::string inside = topic.mid(openIdx + 1, closeIdx - openIdx - 1).toStdString();
    QDate d;
    QTime st;
    if (!parseDateTimeString(inside + ":00", outStart, d, st)) {
        return false;
    }

    const int durMin = std::max(15, tr.getDurationMinutes());
    outEnd = outStart + static_cast<std::time_t>(durMin) * 60;
    const QTime et = st.addSecs(durMin * 60);

    if (outDate) *outDate = d;
    if (outStartTime) *outStartTime = st;
    if (outEndTime) *outEndTime = et;
    return true;
}

int ScheduleValidator::estimatedMatchDurationMin(Tournament::TimeControl ctrl)
{
    switch (ctrl) {
    case Tournament::TimeControl::Blitz:   return 15;
    case Tournament::TimeControl::Rapid:   return 30;
    case Tournament::TimeControl::Classic: return 90;
    }
    return 30;
}

bool ScheduleValidator::intervalsOverlap(std::time_t aStart, std::time_t aEnd,
                                           std::time_t bStart, std::time_t bEnd)
{
    if (aEnd <= aStart || bEnd <= bStart) {
        return false;
    }
    return (aStart < bEnd) && (bStart < aEnd);
}

QVector<ScheduleSlot> ScheduleValidator::collectActiveSlots(const ChessClub &club)
{
    QVector<ScheduleSlot> activeSlots;

    for (const auto &match : club.getMatches()) {
        if (!match || match->isArchived() || match->getResult().isPlayed()) {
            continue;
        }
        if (!match->getWhitePlayer() || !match->getBlackPlayer()) {
            continue;
        }

        std::time_t start = 0;
        QDate d;
        QTime t;
        if (!parseDateTimeString(match->getDate().toString(), start, d, t)) {
            continue;
        }

        Tournament::TimeControl ctrl = Tournament::TimeControl::Rapid;
        if (match->getTournamentId() > 0) {
            if (auto tour = club.findTournamentById(match->getTournamentId())) {
                ctrl = tour->getTimeControl();
            }
        }

        const std::time_t end = start + static_cast<std::time_t>(estimatedMatchDurationMin(ctrl)) * 60;

        ScheduleSlot slot;
        slot.kind = ScheduleEventKind::Match;
        slot.eventId = match->getId();
        slot.start = start;
        slot.end = end;
        slot.label = (match->getTournamentId() > 0)
            ? QString("Турнир #%1 · Партия #%2").arg(match->getTournamentId()).arg(match->getId())
            : QString("Партия #%1").arg(match->getId());

        const int wId = match->getWhitePlayer()->getId();
        const int bId = match->getBlackPlayer()->getId();
        if (wId > 0) slot.memberIds.push_back(wId);
        if (bId > 0 && !slot.memberIds.contains(bId)) slot.memberIds.push_back(bId);

        activeSlots.push_back(std::move(slot));
    }

    for (const auto &ev : club.getEvents()) {
        auto tr = std::dynamic_pointer_cast<TrainingSession>(ev);
        if (!tr || tr->isArchived()) {
            continue;
        }

        const QString title = QString::fromStdString(std::string(tr->getTitle()));
        if (title.contains("отменен", Qt::CaseInsensitive) || title.contains("отменён", Qt::CaseInsensitive)) {
            continue;
        }

        std::time_t start = 0, end = 0;
        if (!parseTrainingSchedule(*tr, start, end)) {
            continue;
        }

        ScheduleSlot slot;
        slot.kind = ScheduleEventKind::Training;
        slot.eventId = tr->getId();
        slot.start = start;
        slot.end = end;
        slot.label = title.isEmpty()
            ? QString("Тренировка #%1").arg(tr->getId())
            : QString("Тренировка «%1»").arg(title);

        if (tr->getCoach() && tr->getCoach()->getId() > 0) {
            slot.memberIds.push_back(tr->getCoach()->getId());
        }
        for (const auto &p : tr->getParticipants()) {
            if (p && p->getId() > 0 && !slot.memberIds.contains(p->getId())) {
                slot.memberIds.push_back(p->getId());
            }
        }

        activeSlots.push_back(std::move(slot));
    }

    return activeSlots;
}

ScheduleConflict ScheduleValidator::findConflict(const ChessClub &club,
                                               const ScheduleSlot &candidate,
                                               const QVector<ScheduleSlot> *precollectedSlots)
{
    ScheduleConflict result;
    if (candidate.memberIds.isEmpty() || candidate.end <= candidate.start) {
        return result;
    }

    const QVector<ScheduleSlot> ownedSlots = precollectedSlots
        ? QVector<ScheduleSlot>()
        : collectActiveSlots(club);
    const QVector<ScheduleSlot> &activeSlots = precollectedSlots ? *precollectedSlots : ownedSlots;

    for (const ScheduleSlot &slot : activeSlots) {
        if (candidate.eventId > 0 && slot.kind == candidate.kind && slot.eventId == candidate.eventId) {
            continue;
        }
        if (!intervalsOverlap(candidate.start, candidate.end, slot.start, slot.end)) {
            continue;
        }

        int sharedId = -1;
        if (slotsShareMember(candidate.memberIds, slot.memberIds, sharedId)) {
            result.hasConflict = true;
            result.memberId = sharedId;
            result.memberName = resolveMemberName(club, sharedId);
            result.conflictingEventId = slot.eventId;
            result.conflictingKind = slot.kind;
            result.conflictingEventLabel = slot.label;
            result.reason = buildConflictReason(club, sharedId, slot);
            return result;
        }
    }

    return result;
}

QVector<ScheduleConflict> ScheduleValidator::findAllConflictsInClub(const ChessClub &club)
{
    QVector<ScheduleConflict> conflicts;
    const QVector<ScheduleSlot> activeSlots = collectActiveSlots(club);

    for (int i = 0; i < activeSlots.size(); ++i) {
        for (int j = i + 1; j < activeSlots.size(); ++j) {
            if (!intervalsOverlap(activeSlots[i].start, activeSlots[i].end,
                                  activeSlots[j].start, activeSlots[j].end)) {
                continue;
            }
            int sharedId = -1;
            if (slotsShareMember(activeSlots[i].memberIds, activeSlots[j].memberIds, sharedId)) {
                ScheduleConflict c;
                c.hasConflict = true;
                c.memberId = sharedId;
                c.memberName = resolveMemberName(club, sharedId);
                c.conflictingEventId = activeSlots[j].eventId;
                c.conflictingKind = activeSlots[j].kind;
                c.conflictingEventLabel = activeSlots[j].label;
                c.reason = buildConflictReason(club, sharedId, activeSlots[j]);
                conflicts.push_back(std::move(c));
            }
        }
    }

    return conflicts;
}