#pragma once

// The RLN badge: what each RLN registry's row shows, worked out from the two answers the
// node gives, and the one badge that sums them up in the header.
//  - delivery_module.rlnState(): the node's RLN bring-up and the registries it uses;
//  - rln_module.get_membership_state(registry, identifier): the membership, or the provisioning
//    step while the node is still getting one (logos-rln-module docs/wire-binding.md).
//
// Copied unchanged from Receiver (xAlisher/receiver-basecamp rln-badge, aea76ea, src/rln_status.*),
// itself from rln_ui (xAlisher/rln-basecamp v04-status, a9d6a1e, src/RlnStatus.*), so the apps word
// the same states the same way, and Booth and Receiver in one Basecamp (one shared delivery node) show
// the same badge. Keep them in step. Only change from Receiver: the "no node" wording (radio_module
// creates the node on the first announce, not when Booth opens: radio_plugin.cpp ensureDeliveryNode).
//
// Plain functions over QtCore only, so tests/run-rln-test.sh covers every shape without a running
// Basecamp. The backend calls them and publishes the result; the view only renders it.

#include <QJsonObject>
#include <QString>
#include <QVariantMap>

namespace rln_status {

// Which registry a row is for. rlnState names both: the relay registry ("Relay" in the view; registryId,
// rlnIdentifier, epochSizeSec) and the Mix one (mixRegistryId, mixRlnIdentifier, mixEpochSizeSec).
enum class Registry { Messaging, Mix };

// Row kinds the view switches on.
inline constexpr const char* kActive = "active";          // a live membership
inline constexpr const char* kAutomatic = "automatic";    // the node is getting one by itself
inline constexpr const char* kTopUp = "topup";            // waiting for the payer to be funded
inline constexpr const char* kRefused = "refused";        // the node gave up, or it failed
inline constexpr const char* kNotStarted = "notStarted";  // RLN isn't up (or no node yet)
inline constexpr const char* kUnknown = "unknown";        // an answer this app can't read
inline constexpr const char* kChecking = "checking";      // a new "No membership", held (holdNoMembership)

// How long a registry may read "No membership" while the node is Ready before the row says so.
inline constexpr qint64 kNoneGraceMs = 60000;

struct Scope {
    QString registryId;
    QString rlnIdentifier;
    int epochSizeSec = 0;
};

// The registry/identifier pair for `which`, read from rlnState's value. Empty registryId when the
// node names none (no node yet, a preset without RLN, or a node that doesn't run Mix).
Scope scopeFor(const QJsonObject& rlnState, Registry which);

// The row when the membership can't be asked for yet: rlnState isn't "Ready", or it names no
// registry for this row. Returns an empty map when the membership should be asked for.
// `nodeCreated` is false when there is no delivery node in this Basecamp yet (radio_module creates it
// when Booth first announces a station; this check never does). A Mix row on a node that names no Mix registry carries
// "unused": true, and badge() leaves it out.
QVariantMap rowBeforeQuery(const QJsonObject& rlnState, Registry which, bool nodeCreated);

// The row for a get_membership_state answer. `epochSizeSec` (from rlnState) labels the rate.
// `tryingForSec` is how long this app has seen the node looking for an allocator for this
// registry (0 when unknown); from a minute on it is said in the automatic row.
QVariantMap rowFromMembership(const QString& answer, int epochSizeSec, qint64 tryingForSec);

// When both rows wait for funds from the same payer: {payer, payerAddress, totalTokens,
// balanceTokens?}. Empty otherwise.
QVariantMap sharedTopUp(const QVariantMap& messaging, const QVariantMap& mix);

// The header badge for the two rows: {state, label}. Worst row first, so the badge shows what
// needs the person most; "active" only when every row in use is active (fail closed: an unknown,
// missing or unreadable row never reads as active).
//   state       label (the view upper-cases it)   when
//   checking    RLN: checking                      a row has no answer yet, or a held "No membership"
//                                                  (holdNoMembership) where it would say none/relay only
//   funds       RLN: needs funds                   a row waits for its payer to be funded
//   refused     RLN: refused                       registration refused, failed, expired or removed
//   allocator   RLN: finding allocator             a row is looking for an allocator (delegating)
//   registering RLN: registering                   a row is past the allocator, not active yet
//   unknown     RLN: can't check                   an answer this app can't read, or a call failed
//   none        RLN: none                          no node, RLN not up, or no membership and none coming
//   relayOnly   RLN: relay only                    Relay active, Mix has none and none coming
//   active      RLN ✓                              every row in use is active
QVariantMap badge(const QVariantMap& relay, const QVariantMap& mix);

// --- funded-fallback hint (shared spec, same wording in rln_ui, receiver_ui, feedback_ui) ---
// provisioning.fallback_reason is free text (rln_module has no reason code yet:
// logos-co/logos-rln-module#7), so it is matched case-insensitively, in this order:
//   credential_used  "credential already used"
//   timeout          "timeout", "timed out", "no answer within"
//   not_found        "no allocator yet", "not joined", "no allocator found", "failed to lookup", "dial failed"
//   other            anything else, or empty
// Only "other" mentions a restart, and never as a promise (G8).
QString fallbackHintClass(const QString& reason);
QString fallbackHint(const QString& reason);

// --- "No membership" hold ---
// The node provisions its registries one after another: right after Relay turns active, Mix reads
// "unknown" with no provisioning ("No membership") for ~10 s before its own allocator search starts.
// noMembershipSince: when this registry first read "No membership" in its current run, given the
// previous value (-1 = none); -1 again for any other row, so a state change resets the timer.
// holdNoMembership: within graceMs of that, the row reads "Checking" (kind checking, badge
// "RLN: checking"); after it, or for any other row, the row passes through unchanged.
qint64 noMembershipSince(const QVariantMap& row, qint64 prevSinceMs, qint64 nowMs);
QVariantMap holdNoMembership(const QVariantMap& row, qint64 sinceMs, qint64 nowMs, qint64 graceMs = kNoneGraceMs);

// --- helpers, exposed for tests ---

// Base units (decimal string, any width) to TestToken: 10^9 base units per TestToken, the scale
// the LEZ wallet app uses (logos-execution-zone-wallet-ui qml/Units.js DECIMALS = 9). Exact:
// string arithmetic, trailing zeros trimmed. Empty for anything but plain digits.
QString tokensFromBaseUnits(const QString& baseUnits);

// Sum of two decimal digit strings, exact at any width. Empty when either isn't plain digits.
QString addDecimal(const QString& a, const QString& b);

// True for exactly 64 hex digits (a 32-byte LEZ account id).
bool isHex64(const QString& s);

// Base58 (Bitcoin alphabet) of the bytes `hex` encodes: how the LEZ wallet shows and takes
// account ids. Empty unless isHex64.
QString base58FromHex64(const QString& hex);

}  // namespace rln_status
