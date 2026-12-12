// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/jobcommand.h"

#include <utility>

namespace pk::app {
namespace {

// The id of steps that change settings alone.
constexpr int kSettingsId = 1;

} // namespace

bool JobState::sameAs(const JobState &other) const
{
    if (settings && other.settings && *settings != *other.settings)
        return false;
    return !images || !other.images || sameImages(*images, *other.images);
}

QStringList changedSettings(const QVariantMap &a, const QVariantMap &b)
{
    QStringList keys;
    for (auto it = a.cbegin(); it != a.cend(); ++it) {
        if (b.value(it.key()) != it.value())
            keys << it.key();
    }
    for (auto it = b.cbegin(); it != b.cend(); ++it) {
        if (!a.contains(it.key()))
            keys << it.key();
    }
    keys.sort();
    return keys;
}

JobCommand::JobCommand(const QString &text, JobState before, JobState after, Capture capture,
                       Restore restore)
    : QUndoCommand(text)
    , m_before(std::move(before))
    , m_after(std::move(after))
    , m_capture(std::move(capture))
    , m_restore(std::move(restore))
{
}

void JobCommand::undo()
{
    m_after = m_capture(m_after);
    m_restore(m_before);
}

void JobCommand::redo()
{
    if (!m_pushed) {
        m_pushed = true;
        return;
    }
    m_before = m_capture(m_before);
    m_restore(m_after);
}

bool JobCommand::settingsOnly() const
{
    return m_before.settings && !m_before.images;
}

int JobCommand::id() const
{
    return settingsOnly() ? kSettingsId : -1;
}

bool JobCommand::mergeWith(const QUndoCommand *other)
{
    const auto *next = dynamic_cast<const JobCommand *>(other);
    if (!next || !settingsOnly() || !next->settingsOnly()
        || changedSettings(*m_before.settings, *m_after.settings)
               != changedSettings(*next->m_before.settings, *next->m_after.settings)) {
        return false;
    }
    m_after = next->m_after;
    // Back where it started: no step at all.
    setObsolete(*m_after.settings == *m_before.settings);
    return true;
}

} // namespace pk::app
