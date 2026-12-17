#pragma once
// What Booth shows for an rln_module.get_membership_state answer. Header-only and Qt Core only, so
// tests/run-rln-state-test.sh can check it without the Logos SDK.
#include <QJsonObject>
#include <QString>

namespace booth {

// o: the parsed get_membership_state answer, or {error: {...}}. Returns "active" | "inactive" | "unknown".
inline QString rlnFromMembership(const QJsonObject& o)
{
    const QString s = o.value(QStringLiteral("state")).toString();
    if (s.isEmpty()) return QStringLiteral("unknown");
    return s == QLatin1String("active") ? QStringLiteral("active") : QStringLiteral("inactive");
}

} // namespace booth
