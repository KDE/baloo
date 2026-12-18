/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2011 Sebastian Trueg <trueg@kde.org>
    SPDX-FileCopyrightText: 2013-2014 Vishesh Handa <me@vhanda.in>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "pendingfilequeue.h"

#include <memory>

#include <QDateTime>

using namespace Baloo;

namespace
{
void correctDayWraparound(int &msecs)
{
    // QTime(00, 01).addSecs(120) is "00:03", and
    // QTime(00, 01).secsTo({00, 03) is 120
    // QTime(23, 59).addSecs(120) is "00:01", but
    // QTime(23, 59).secsTo({00, 01) is -86280
    // Consider all negative differences more than half a day as caused by wraparound
    if (msecs < (-86400000 / 2)) {
        msecs += 86400000;
    }
}
} // namespace <anonymous>

PendingFileQueue::PendingFileQueue(QObject* parent)
    : QObject(parent)
{
    m_cacheTimer.setInterval(10);
    m_cacheTimer.setSingleShot(true);
    connect(&m_cacheTimer, &QTimer::timeout, this, [this] {
        PendingFileQueue::processCache(QTime::currentTime());
    });

    m_trackingTime = 120 * 1000;

    m_clearRecentlyEmittedTimer.setInterval(m_trackingTime);
    m_clearRecentlyEmittedTimer.setSingleShot(true);
    connect(&m_clearRecentlyEmittedTimer, &QTimer::timeout, this, [this] {
        PendingFileQueue::clearRecentlyEmitted(QTime::currentTime());
    });

    m_minTimeout = 5 * 1000;
    m_maxTimeout = 60 * 1000;
    m_pendingFilesTimer.setInterval(m_minTimeout);
    m_pendingFilesTimer.setSingleShot(true);
    connect(&m_pendingFilesTimer, &QTimer::timeout, this, [this] {
        PendingFileQueue::processPendingFiles(QTime::currentTime());
    });
}

PendingFileQueue::~PendingFileQueue()
{
}

void PendingFileQueue::enqueue(const PendingFile& file)
{
    // If we get an event to remove /home/A, remove all events for everything under /home/A/

    if (file.shouldRemoveIndex() && file.path().endsWith(QLatin1Char('/'))) {
        auto it = m_cache.begin();
        while (it != m_cache.end()) {
            const auto &name = it.value().first.path();
            if (name.startsWith(file.path())) {
                m_pendingFiles.remove(name);
                m_recentlyEmitted.remove(name);
                it = m_cache.erase(it);
            } else {
                it++;
            }
        }
    }

    if (file.shouldRemoveIndex()) {
        m_cache.remove(file.path());
        m_pendingFiles.remove(file.path());
        Q_EMIT removeFileIndex(file.path());
        return;
    }

    auto idx = m_cache.find(file.path());
    if (idx == m_cache.end()) {
        m_cache.insert(file.path(), {file, m_cacheSequenceCounter});
        m_cacheSequenceCounter++;

    } else {
        idx.value().first.merge(file);
    }

    m_cacheTimer.start();
}

void PendingFileQueue::processCache(const QTime& currentTime)
{
    const std::vector<std::pair<PendingFile, qsizetype>> cache = [this] {
        std::vector<std::pair<PendingFile, qsizetype>> t;
        t.reserve(m_cache.size());
        for (auto [_, v] : m_cache.asKeyValueRange()) {
            t.emplace_back(v);
        }
        std::ranges::sort(t, [](const auto &a, const auto &b) {
            return a.second < b.second;
        });
        return t;
    }();
    m_cache.clear();
    m_cacheSequenceCounter = 0;

    for (const auto &[file, i] : cache) {
        if (file.shouldIndexXAttrOnly()) {
            Q_EMIT indexXAttr(file.path());
        }
        else if (file.shouldIndexContents()) {
            if (auto pendingIt = m_pendingFiles.find(file.path()); //
                pendingIt != m_pendingFiles.end()) {
                QTime time = pendingIt.value();

                int msecondsLeft = currentTime.msecsTo(time);
                correctDayWraparound(msecondsLeft);

                msecondsLeft = qBound(m_minTimeout, msecondsLeft * 2, m_maxTimeout);

                time = currentTime.addMSecs(msecondsLeft);
                pendingIt.value() = time;

            } else if (m_recentlyEmitted.contains(file.path())) {
                QTime time = currentTime.addMSecs(m_minTimeout);
                m_pendingFiles[file.path()] = time;

            } else {
                if (file.isNewFile()) {
                    Q_EMIT indexNewFile(file.path());
                } else {
                    Q_EMIT indexModifiedFile(file.path());
                }
                m_recentlyEmitted.insert(file.path(), currentTime);
            }
        } else {
            Q_ASSERT_X(false, "FileWatch", "The PendingFile should always have some flags set");
        }
    }

    if (!m_pendingFiles.isEmpty() && !m_pendingFilesTimer.isActive()) {
        m_pendingFilesTimer.setInterval(m_minTimeout);
        m_pendingFilesTimer.start();
    }

    if (!m_recentlyEmitted.isEmpty() && !m_clearRecentlyEmittedTimer.isActive()) {
        m_clearRecentlyEmittedTimer.setInterval(m_trackingTime);
        m_clearRecentlyEmittedTimer.start();
    }
}

void PendingFileQueue::clearRecentlyEmitted(const QTime& time)
{
    int nextUpdate = m_trackingTime;

    for (auto it = m_recentlyEmitted.begin(); it != m_recentlyEmitted.end();) {
        int msecondsSinceEmitted = it.value().msecsTo(time);
        correctDayWraparound(msecondsSinceEmitted);
        if (msecondsSinceEmitted >= m_trackingTime) {
            it = m_recentlyEmitted.erase(it);
        } else {
            int timeLeft = m_trackingTime - msecondsSinceEmitted;
            nextUpdate = qMin(nextUpdate, timeLeft);
            ++it;
        }
    }

    if (!m_recentlyEmitted.isEmpty()) {
        m_clearRecentlyEmittedTimer.setInterval(nextUpdate);
        m_clearRecentlyEmittedTimer.start();
    }
}

void PendingFileQueue::processPendingFiles(const QTime& currentTime)
{
    int nextUpdate = m_maxTimeout;
    for (auto it = m_pendingFiles.begin(); it != m_pendingFiles.end();) {
        int mSecondsLeft = currentTime.msecsTo(it.value());
        correctDayWraparound(mSecondsLeft);
        if (mSecondsLeft <= 0) {
            Q_EMIT indexModifiedFile(it.key());
            m_recentlyEmitted.insert(it.key(), currentTime);
            it = m_pendingFiles.erase(it);
        } else {
            nextUpdate = qMin(mSecondsLeft, nextUpdate);
            ++it;
        }
    }

    if (!m_pendingFiles.isEmpty()) {
        m_pendingFilesTimer.setInterval(nextUpdate);
        m_pendingFilesTimer.start();
    }

    if (!m_recentlyEmitted.isEmpty() && !m_clearRecentlyEmittedTimer.isActive()) {
        m_clearRecentlyEmittedTimer.setInterval(m_trackingTime);
        m_clearRecentlyEmittedTimer.start();
    }
}

void PendingFileQueue::setTrackingTime(int seconds)
{
    m_trackingTime = seconds * 1000;
}

void PendingFileQueue::setMinimumTimeout(int seconds)
{
    m_minTimeout = seconds * 1000;
}

void PendingFileQueue::setMaximumTimeout(int seconds)
{
    m_maxTimeout = seconds * 1000;
}

#include "moc_pendingfilequeue.cpp"
