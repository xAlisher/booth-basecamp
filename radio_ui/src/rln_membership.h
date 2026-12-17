#pragma once
// What Booth shows for an rln_module.get_membership_state answer. Header-only and Qt Core only, so
// tests/run-rln-state-test.sh can check it without the Logos SDK.
//
// State vocabulary: logos-rln-module 0.20.3 (8eea90c) rust-lib/rln_module.lidl, get_membership_state:
// pending | failed | active | grace_period | expired | erased_awaits_withdrawal | slashed | erased | unknown,
// and "unknown" carries a "provisioning" object while the node is getting one. Usable (sending works) is
// active | grace_period, as MembershipState::is_usable() in rust-lib/src/lifecycle.rs.
#include <QJsonObject>
#include <QString>

namespace booth {

// o: the parsed get_membership_state answer, or {error: {...}}.
// Returns "active" (usable) | "acquiring" (the node is getting one) | "inactive" (read: none usable, the
// No RLN chip) | "unknown" (couldn't read it, or a state or step this build doesn't know: no chip, G8).
inline QString rlnFromMembership(const QJsonObject& o)
{
    const QString s = o.value(QStringLiteral("state")).toString();
    if (s.isEmpty()) return QStringLiteral("unknown");
    // A membership in its grace period (after the term, before expiry) still sends.
    if (s == QLatin1String("active") || s == QLatin1String("grace_period")) return QStringLiteral("active");
    if (s == QLatin1String("pending")) return QStringLiteral("acquiring");   // submitted, not yet confirmed
    if (s == QLatin1String("failed") || s == QLatin1String("expired") || s == QLatin1String("erased")
        || s == QLatin1String("erased_awaits_withdrawal") || s == QLatin1String("slashed"))
        return QStringLiteral("inactive");
    if (s != QLatin1String("unknown")) return QStringLiteral("unknown");
    // "unknown" with no provisioning: no record, this node was never given one.
    if (!o.contains(QStringLiteral("provisioning"))) return QStringLiteral("inactive");
    const QString step = o.value(QStringLiteral("provisioning")).toObject().value(QStringLiteral("step")).toString();
    if (step == QLatin1String("delegating") || step == QLatin1String("waiting_for_wallet")
        || step == QLatin1String("registering"))
        return QStringLiteral("acquiring");
    // Stuck on the user (funds) or refused: none, and the RLN Membership app says what to do.
    if (step == QLatin1String("awaiting_funding") || step == QLatin1String("refused")) return QStringLiteral("inactive");
    return QStringLiteral("unknown");
}

} // namespace booth
