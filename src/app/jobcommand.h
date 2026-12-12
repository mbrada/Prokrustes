// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/imagelist.h"

#include <QStringList>
#include <QUndoCommand>
#include <QVariantMap>

#include <functional>
#include <optional>

namespace cs::app {

// What the undo history keeps of a job: its settings, its images, or both.
struct JobState
{
    std::optional<QVariantMap> settings; // by their names in the settings file
    std::optional<ImageListState> images;

    // The same settings and images, each part compared where both states have it.
    bool sameAs(const JobState &other) const;
};

// The names of the settings that differ between `a` and `b`, in order.
QStringList changedSettings(const QVariantMap &a, const QVariantMap &b);

// A step of the undo history: the job before and after a change, which happened before
// the step was pushed. Undoing it restores the state before, redoing it the state after.
// Each time, the state it leaves is taken again first, so that it keeps what happened
// since: images that were read, another current image, controls that follow the layout.
class JobCommand : public QUndoCommand
{
public:
    // The job as it is now, with the parts the given state has.
    using Capture = std::function<JobState(const JobState &parts)>;
    using Restore = std::function<void(const JobState &state)>;

    JobCommand(const QString &text, JobState before, JobState after, Capture capture,
               Restore restore);

    void undo() override;
    void redo() override;
    // Changes of the same settings, one after another, are one step.
    int id() const override;
    bool mergeWith(const QUndoCommand *other) override;

private:
    bool settingsOnly() const;

    JobState m_before;
    JobState m_after;
    Capture m_capture;
    Restore m_restore;
    bool m_pushed = false; // push() redoes it, but the change has happened already
};

} // namespace cs::app
