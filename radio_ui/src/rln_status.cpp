#include "rln_status.h"

#include <QJsonDocument>
#include <QJsonValue>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <initializer_list>
#include <vector>

namespace rln_status {
namespace {

constexpr int kTokenDecimals = 9;  // 1 TestToken = 10^9 base units (see tokensFromBaseUnits)

bool isDigits(const QString& s)
{
    static const QRegularExpression re(QStringLiteral("^[0-9]+$"));
    return re.match(s).hasMatch();
}

QString stripLeadingZeros(const QString& s)
{
    int i = 0;
    while (i < s.size() - 1 && s.at(i) == QLatin1Char('0'))
        ++i;
    return s.mid(i);
}

QString epochLabel(int sec)
{
    if (sec <= 0)
        return {};
    if (sec % 60 == 0)
        return QStringLiteral("%1 min").arg(sec / 60);
    return QStringLiteral("%1 s").arg(sec);
}

// Whole minutes and hours; callers only ask for a minute or more.
QString durationLabel(qint64 sec)
{
    if (sec < 3600)
        return QStringLiteral("%1 min").arg(sec / 60);
    return QStringLiteral("%1 h %2 min").arg(sec / 3600).arg((sec % 3600) / 60);
}

QVariantMap row(const char* kind, const QString& title, const QString& detail)
{
    return {{QStringLiteral("kind"), QString::fromLatin1(kind)},
            {QStringLiteral("title"), title},
            {QStringLiteral("detail"), detail}};
}

QString str(const QJsonObject& o, const char* key)
{
    return o.value(QLatin1String(key)).toString();
}

QVariantMap topUpRow(const QJsonObject& p)
{
    const QString payer = str(p, "payer").toLower();
    const QString required = str(p, "required");
    const QString price = str(p, "price");
    const QString feeReserve = str(p, "fee_reserve");
    const bool hasBalance = p.contains(QStringLiteral("balance"));
    const QString balance = str(p, "balance");

    // Show an address and an amount only when both are exactly what the step promises: a 32-byte
    // account and a whole number of base units. Anything else would put a guess where someone
    // sends money (G3, G8).
    if (!isHex64(payer) || !isDigits(required) || (hasBalance && !isDigits(balance)))
        return row(kUnknown, QStringLiteral("Can't read the top-up request"),
                   QStringLiteral("The node asked for funds, but its answer is missing the account or "
                                  "the amount. Nothing to send yet."));

    const QString requiredTokens = tokensFromBaseUnits(required);
    QVariantMap r = row(kTopUp, QStringLiteral("Needs a top-up"),
                        QStringLiteral("Send %1 TestToken to this account to register.").arg(requiredTokens));
    r.insert(QStringLiteral("payer"), payer);
    r.insert(QStringLiteral("payerAddress"), base58FromHex64(payer));
    r.insert(QStringLiteral("required"), required);
    r.insert(QStringLiteral("requiredTokens"), requiredTokens);
    if (isDigits(price) && isDigits(feeReserve))
        r.insert(QStringLiteral("breakdown"),
                 QStringLiteral("%1 TestToken for the membership plus %2 TestToken kept for fees.")
                     .arg(tokensFromBaseUnits(price), tokensFromBaseUnits(feeReserve)));
    if (hasBalance)
        r.insert(QStringLiteral("balanceTokens"), tokensFromBaseUnits(balance));
    const QString why = str(p, "fallback_reason");
    if (!why.isEmpty())
        r.insert(QStringLiteral("note"), QStringLiteral("Why not free: %1").arg(why));
    r.insert(QStringLiteral("hint"), fallbackHint(why));
    r.insert(QStringLiteral("hintClass"), fallbackHintClass(why));
    return r;
}

QVariantMap provisioningRow(const QJsonObject& p, qint64 tryingForSec)
{
    const QString step = str(p, "step");
    const QString detail = str(p, "detail");
    const QString why = str(p, "fallback_reason");
    const QString title = QStringLiteral("Getting one automatically");

    if (step == QLatin1String("awaiting_funding"))
        return topUpRow(p);

    QVariantMap r;
    if (step == QLatin1String("delegating")) {
        QString d = QStringLiteral("Looking for an allocator that grants one for free.");
        if (tryingForSec >= 60)
            d += QStringLiteral(" Trying for at least %1.").arg(durationLabel(tryingForSec));
        r = row(kAutomatic, title, d);
    } else if (step == QLatin1String("waiting_for_wallet")) {
        r = row(kAutomatic, title, QStringLiteral("Setting up the account that pays for it."));
    } else if (step == QLatin1String("registering")) {
        r = row(kAutomatic, title, QStringLiteral("Registering it on the chain."));
    } else if (step == QLatin1String("done")) {
        r = row(kAutomatic, title, QStringLiteral("Registered. Waiting for the chain to confirm it."));
    } else if (step == QLatin1String("refused")) {
        const QString reason = !detail.isEmpty() ? detail : why;
        return row(kRefused, QStringLiteral("Refused"),
                   reason.isEmpty() ? QStringLiteral("The node stopped trying and gave no reason.") : reason);
    } else {
        return row(kUnknown, QStringLiteral("Unknown step"),
                   QStringLiteral("The node reports a step this app doesn't know: \"%1\".").arg(step));
    }
    r.insert(QStringLiteral("step"), step);
    if (!why.isEmpty()) {
        r.insert(QStringLiteral("note"), QStringLiteral("Last try: %1").arg(why));
        // Delegating with a fallback reason: the free route already failed once; say what to do.
        // Still looking with no fallback yet: no hint, the row's own text is enough.
        if (step == QLatin1String("delegating")) {
            r.insert(QStringLiteral("hint"), fallbackHint(why));
            r.insert(QStringLiteral("hintClass"), fallbackHintClass(why));
        }
    }
    return r;
}

}  // namespace

Scope scopeFor(const QJsonObject& rlnState, Registry which)
{
    const bool mix = which == Registry::Mix;
    Scope s;
    s.registryId = str(rlnState, mix ? "mixRegistryId" : "registryId");
    s.rlnIdentifier = str(rlnState, mix ? "mixRlnIdentifier" : "rlnIdentifier");
    s.epochSizeSec = rlnState.value(QLatin1String(mix ? "mixEpochSizeSec" : "epochSizeSec")).toInt();
    return s;
}

QVariantMap rowBeforeQuery(const QJsonObject& rlnState, Registry which, bool nodeCreated)
{
    const QString notStarted = QStringLiteral("Not started");
    if (!nodeCreated)
        return row(kNotStarted, notStarted, QStringLiteral("The messaging node isn't running yet. Booth starts it when it first announces your station. This panel updates by itself."));

    const QString state = str(rlnState, "state");
    const QString message = str(rlnState, "message");
    if (state == QLatin1String("Disabled"))
        return row(kNotStarted, notStarted,
                   QStringLiteral("The messaging node runs without RLN on this network, so there is no "
                                  "membership to get."));
    if (state == QLatin1String("Initializing"))
        return row(kNotStarted, notStarted, QStringLiteral("RLN is starting up."));
    if (state == QLatin1String("Failed"))
        return row(kNotStarted, notStarted,
                   message.isEmpty() ? QStringLiteral("RLN failed to start.")
                                     : QStringLiteral("RLN failed to start: %1").arg(message));
    if (state != QLatin1String("Ready"))
        return row(kUnknown, QStringLiteral("Unknown"),
                   QStringLiteral("The node reports an RLN state this app doesn't know: \"%1\".").arg(state));

    const Scope s = scopeFor(rlnState, which);
    if (s.registryId.isEmpty() || s.rlnIdentifier.isEmpty()) {
        if (which == Registry::Messaging)
            return row(kNotStarted, notStarted, QStringLiteral("The node names no registry to join."));
        QVariantMap r = row(kNotStarted, notStarted, QStringLiteral("This node doesn't use Mix."));
        r.insert(QStringLiteral("unused"), true);
        return r;
    }
    return {};
}

QVariantMap rowFromMembership(const QString& answer, int epochSizeSec, qint64 tryingForSec)
{
    const QJsonDocument doc = QJsonDocument::fromJson(answer.toUtf8());
    if (!doc.isObject())
        return row(kUnknown, QStringLiteral("Unknown"), QStringLiteral("Couldn't read the node's answer."));
    const QJsonObject o = doc.object();

    // tstr methods carry errors in-band: {"error":{"class","kind",…}}; switch on class.
    if (o.value(QStringLiteral("error")).isObject()) {
        const QJsonObject e = o.value(QStringLiteral("error")).toObject();
        if (str(e, "class") == QLatin1String("not_ready"))
            return row(kNotStarted, QStringLiteral("Not started"), QStringLiteral("RLN is starting up."));
        const QString kind = str(e, "kind");
        return row(kUnknown, QStringLiteral("Unknown"),
                   QStringLiteral("Couldn't read the membership (%1).").arg(kind.isEmpty() ? str(e, "class") : kind));
    }

    const QString state = str(o, "state");
    if (state == QLatin1String("active")) {
        const int leaf = o.value(QStringLiteral("leaf_index")).toInt(-1);
        const int rate = o.value(QStringLiteral("rate_limit")).toInt(0);
        QStringList parts;
        if (leaf >= 0)
            parts << QStringLiteral("Leaf %1").arg(leaf);
        if (rate > 0) {
            const QString epoch = epochLabel(epochSizeSec);
            parts << (epoch.isEmpty() ? QStringLiteral("up to %1 messages per epoch").arg(rate)
                                      : QStringLiteral("up to %1 messages per epoch (%2)").arg(rate).arg(epoch));
        }
        QVariantMap r = row(kActive, QStringLiteral("Active"),
                            parts.isEmpty() ? QStringLiteral("This node can send.") : parts.join(QStringLiteral(", ")) + QLatin1Char('.'));
        if (leaf >= 0)
            r.insert(QStringLiteral("leafIndex"), leaf);
        if (rate > 0)
            r.insert(QStringLiteral("rateLimit"), rate);
        return r;
    }
    if (state == QLatin1String("pending")) {
        QVariantMap r = row(kAutomatic, QStringLiteral("Getting one automatically"),
                            QStringLiteral("Registration sent. Waiting for the chain to confirm it."));
        r.insert(QStringLiteral("step"), QStringLiteral("pending"));
        return r;
    }
    if (state == QLatin1String("failed")) {
        const QString reason = str(o, "failed_reason");
        return row(kRefused, QStringLiteral("Registration failed"),
                   reason.isEmpty() ? QStringLiteral("The node gave no reason.") : reason);
    }
    if (state == QLatin1String("expired") || state == QLatin1String("erased")) {
        const bool expired = state == QLatin1String("expired");
        const QString reason = str(o, "failed_reason");
        QString d = expired ? QStringLiteral("This membership has expired.") : QStringLiteral("This membership was removed.");
        if (!reason.isEmpty())
            d += QStringLiteral(" Reason: %1").arg(reason);
        return row(kRefused, expired ? QStringLiteral("Expired") : QStringLiteral("Removed"), d);
    }
    if (state == QLatin1String("unknown")) {
        if (o.value(QStringLiteral("provisioning")).isObject())
            return provisioningRow(o.value(QStringLiteral("provisioning")).toObject(), tryingForSec);
    {
        QVariantMap r = row(kNotStarted, QStringLiteral("No membership"),
                            QStringLiteral("The node has none for this registry and isn't getting one."));
        r.insert(QStringLiteral("noMembership"), true);  // holdNoMembership keys on this
        return r;
    }
    }
    return row(kUnknown, QStringLiteral("Unknown"),
               QStringLiteral("The node reports a membership state this app doesn't know: \"%1\".").arg(state));
}

QVariantMap sharedTopUp(const QVariantMap& messaging, const QVariantMap& mix)
{
    const QString topUp = QString::fromLatin1(kTopUp);
    const QString kindKey = QStringLiteral("kind");
    const QString payerKey = QStringLiteral("payer");
    if (messaging.value(kindKey).toString() != topUp || mix.value(kindKey).toString() != topUp)
        return {};
    if (messaging.value(payerKey).toString() != mix.value(payerKey).toString())
        return {};
    const QString total = addDecimal(messaging.value(QStringLiteral("required")).toString(),
                                     mix.value(QStringLiteral("required")).toString());
    if (total.isEmpty())
        return {};
    QVariantMap s{{payerKey, messaging.value(payerKey)},
                  {QStringLiteral("payerAddress"), messaging.value(QStringLiteral("payerAddress"))},
                  {QStringLiteral("totalTokens"), tokensFromBaseUnits(total)}};
    if (messaging.contains(QStringLiteral("balanceTokens")))
        s.insert(QStringLiteral("balanceTokens"), messaging.value(QStringLiteral("balanceTokens")));
    return s;
}

QVariantMap badge(const QVariantMap& relay, const QVariantMap& mix)
{
    struct Level {
        const char* state;
        const char* label;
    };
    // Worst first: the badge shows the first level any row in use is at.
    static const Level kLevels[] = {
        {"checking", "RLN: checking"},          {"funds", "RLN: needs funds"},
        {"refused", "RLN: refused"},            {"allocator", "RLN: finding allocator"},
        {"registering", "RLN: registering"},    {"unknown", "RLN: can't check"},
        {"none", "RLN: none"},                  {"relayOnly", "RLN: relay only"},
        {"active", "RLN \u2713"},
    };
    const QString kindKey = QStringLiteral("kind");
    auto levelOf = [&kindKey](const QVariantMap& r) -> int {
        const QString kind = r.value(kindKey).toString();
        if (kind.isEmpty())
            return 0;  // no answer yet
        if (kind == QLatin1String(kChecking))
            return 6;  // a held "No membership": ranks as "none" here, then reads "checking" below
        if (kind == QLatin1String(kTopUp))
            return 1;
        if (kind == QLatin1String(kRefused))
            return 2;
        if (kind == QLatin1String(kAutomatic))
            return r.value(QStringLiteral("step")).toString() == QLatin1String("delegating") ? 3 : 4;
        if (kind == QLatin1String(kNotStarted))
            return 6;
        if (kind == QLatin1String(kActive))
            return 8;
        return 5;  // kUnknown, or a kind this function doesn't know
    };
    const int relayLevel = levelOf(relay);
    int level = relayLevel;
    if (!mix.value(QStringLiteral("unused")).toBool()) {
        const int mixLevel = levelOf(mix);
        // Relay active and Mix with none and none coming: say so, rather than "none" for the whole node.
        level = (relayLevel == 8 && mixLevel == 6) ? 7 : std::min(level, mixLevel);
    }
    // A held "No membership" reads "checking" only where the badge would otherwise say none, relay
    // only or active; a row that needs more (funds, refused, finding an allocator…) still shows.
    const QString checking = QString::fromLatin1(kChecking);
    const bool held = relay.value(kindKey).toString() == checking
                      || (!mix.value(QStringLiteral("unused")).toBool() && mix.value(kindKey).toString() == checking);
    if (held && level >= 6)
        level = 0;
    return {{QStringLiteral("state"), QString::fromLatin1(kLevels[level].state)},
            {QStringLiteral("label"), QString::fromUtf8(kLevels[level].label)}};
}

QString fallbackHintClass(const QString& reason)
{
    const QString r = reason.toLower();
    auto any = [&r](std::initializer_list<const char*> needles) {
        for (const char* n : needles)
            if (r.contains(QLatin1String(n)))
                return true;
        return false;
    };
    if (any({"credential already used"}))
        return QStringLiteral("credential_used");
    if (any({"timeout", "timed out", "no answer within"}))
        return QStringLiteral("timeout");
    if (any({"no allocator yet", "not joined", "no allocator found", "failed to lookup", "dial failed"}))
        return QStringLiteral("not_found");
    return QStringLiteral("other");
}

QString fallbackHint(const QString& reason)
{
    const QString c = fallbackHintClass(reason);
    if (c == QLatin1String("credential_used"))
        return QStringLiteral("This node already used its free membership. Top up to register.");
    if (c == QLatin1String("timeout"))
        return QStringLiteral("The allocator didn't answer in time, and it may have used up this node's free "
                              "membership already. Top up to register now.");
    if (c == QLatin1String("not_found"))
        return QStringLiteral("Still looking for an allocator. It retries every minute. You can also top up to "
                              "register now.");
    return QStringLiteral("Top up to register now. Restarting Basecamp and opening an app that sends messages "
                          "tries the allocator again.");
}

qint64 noMembershipSince(const QVariantMap& row, qint64 prevSinceMs, qint64 nowMs)
{
    if (!row.value(QStringLiteral("noMembership")).toBool())
        return -1;
    return prevSinceMs >= 0 ? prevSinceMs : nowMs;
}

QVariantMap holdNoMembership(const QVariantMap& row, qint64 sinceMs, qint64 nowMs, qint64 graceMs)
{
    if (!row.value(QStringLiteral("noMembership")).toBool() || sinceMs < 0 || nowMs - sinceMs >= graceMs)
        return row;
    return {{QStringLiteral("kind"), QString::fromLatin1(kChecking)},
            {QStringLiteral("title"), QStringLiteral("Checking")},
            {QStringLiteral("detail"), QStringLiteral("Checking RLN\u2026")}};
}

QString tokensFromBaseUnits(const QString& baseUnits)
{
    if (!isDigits(baseUnits))
        return {};
    QString digits = stripLeadingZeros(baseUnits);
    if (digits.size() <= kTokenDecimals)
        digits = QString(kTokenDecimals + 1 - digits.size(), QLatin1Char('0')) + digits;
    const QString whole = digits.left(digits.size() - kTokenDecimals);
    QString frac = digits.right(kTokenDecimals);
    while (frac.endsWith(QLatin1Char('0')))
        frac.chop(1);
    return frac.isEmpty() ? whole : whole + QLatin1Char('.') + frac;
}

QString addDecimal(const QString& a, const QString& b)
{
    if (!isDigits(a) || !isDigits(b))
        return {};
    QString out;
    int carry = 0;
    for (int i = a.size() - 1, j = b.size() - 1; i >= 0 || j >= 0 || carry; --i, --j) {
        const int sum = (i >= 0 ? a.at(i).digitValue() : 0) + (j >= 0 ? b.at(j).digitValue() : 0) + carry;
        out.prepend(QChar(QLatin1Char('0' + sum % 10)));
        carry = sum / 10;
    }
    return stripLeadingZeros(out);
}

bool isHex64(const QString& s)
{
    static const QRegularExpression re(QStringLiteral("^[0-9a-fA-F]{64}$"));
    return re.match(s).hasMatch();
}

QString base58FromHex64(const QString& hex)
{
    if (!isHex64(hex))
        return {};
    static const char* kAlphabet = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
    const QByteArray bytes = QByteArray::fromHex(hex.toLatin1());
    int zeros = 0;
    while (zeros < bytes.size() && static_cast<unsigned char>(bytes.at(zeros)) == 0)
        ++zeros;
    std::vector<unsigned char> b58(static_cast<size_t>(bytes.size()) * 138 / 100 + 1, 0);
    int length = 0;
    for (int i = zeros; i < bytes.size(); ++i) {
        int carry = static_cast<unsigned char>(bytes.at(i));
        int j = 0;
        for (auto it = b58.rbegin(); (carry != 0 || j < length) && it != b58.rend(); ++it, ++j) {
            carry += 256 * (*it);
            *it = static_cast<unsigned char>(carry % 58);
            carry /= 58;
        }
        length = j;
    }
    QString out(zeros, QLatin1Char('1'));
    for (size_t i = b58.size() - static_cast<size_t>(length); i < b58.size(); ++i)
        out.append(QLatin1Char(kAlphabet[b58[i]]));
    return out;
}

}  // namespace rln_status
