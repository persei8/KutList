// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "kutlistcore_export.h"
#include "project.h"

#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace KutList
{

/// Reading and writing of .kutlist project files (JSON).
///
/// Lengths are written in millimetres with one decimal so that files stay
/// readable and diffable. The "version" field allows later migrations.
namespace ProjectIO
{

struct LoadResult {
    bool ok = false;
    QString error; ///< English error message for logs; the UI shows its own text
    Project project;
};

KUTLISTCORE_EXPORT QJsonObject toJson(const Project &project);
KUTLISTCORE_EXPORT LoadResult fromJson(const QJsonObject &json);

KUTLISTCORE_EXPORT QByteArray serialize(const Project &project);
KUTLISTCORE_EXPORT LoadResult deserialize(const QByteArray &data);

KUTLISTCORE_EXPORT bool save(const Project &project, const QString &path, QString *error = nullptr);
KUTLISTCORE_EXPORT LoadResult load(const QString &path);

} // namespace ProjectIO
} // namespace KutList
