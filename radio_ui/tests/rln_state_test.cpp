// Standalone test for booth::rlnFromMembership (src/rln_membership.h): what Booth's header shows for each
// rln_module.get_membership_state answer. Qt Core only, no Logos SDK. Build + run: tests/run-rln-state-test.sh
// State vocabulary: logos-rln-module 0.20.3 (8eea90c) rust-lib/rln_module.lidl get_membership_state, and
// MembershipState::is_usable() in rust-lib/src/lifecycle.rs (usable = active | grace_period).
#include "rln_membership.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <cstdio>

static int passes = 0, fails = 0;

static void expect(const char* answer, const char* want)
{
    const QString got = booth::rlnFromMembership(QJsonDocument::fromJson(QByteArray(answer)).object());
    const bool ok = got == QLatin1String(want);
    std::printf("%s: %s -> %s (want %s)\n", ok ? "PASS" : "FAIL", answer, qPrintable(got), want);
    ok ? ++passes : ++fails;
}

int main()
{
    // Usable: sending works, so no "No RLN".
    expect(R"({"registry_id":"r","state":"active","leaf_index":7,"rate_limit":100})", "active");
    expect(R"({"registry_id":"r","state":"grace_period","leaf_index":7,"rate_limit":100})", "active");

    // On its way: the node is getting one. "Getting membership", not "No RLN".
    expect(R"({"registry_id":"r","state":"pending"})", "acquiring");
    expect(R"({"registry_id":"r","state":"unknown","provisioning":{"step":"delegating"}})", "acquiring");
    expect(R"({"registry_id":"r","state":"unknown","provisioning":{"step":"waiting_for_wallet"}})", "acquiring");
    expect(R"({"registry_id":"r","state":"unknown","provisioning":{"step":"registering"}})", "acquiring");

    // No usable membership, read as such: "No RLN" (the RLN Membership app says why and what to do).
    expect(R"({"registry_id":"r","state":"unknown"})", "inactive");   // LIDL: no record, never given one
    expect(R"({"registry_id":"r","state":"unknown","provisioning":{"step":"awaiting_funding","payer":"ab","required":"5"}})", "inactive");
    expect(R"({"registry_id":"r","state":"unknown","provisioning":{"step":"refused","fallback_code":"refused"}})", "inactive");
    expect(R"({"registry_id":"r","state":"expired"})", "inactive");
    expect(R"({"registry_id":"r","state":"failed","failed_reason":"x","retryable":true})", "inactive");
    expect(R"({"registry_id":"r","state":"erased","failed_reason":"x"})", "inactive");
    expect(R"({"registry_id":"r","state":"erased_awaits_withdrawal"})", "inactive");
    expect(R"({"registry_id":"r","state":"slashed"})", "inactive");

    // Can't tell: "unknown", which shows neither "No RLN" nor anything that says it's fine (G8).
    expect(R"({"error":{"class":"internal","kind":"ambiguous_selection"}})", "unknown");
    expect(R"({})", "unknown");
    expect(R"(not json)", "unknown");
    expect(R"({"registry_id":"r","state":7})", "unknown");
    expect(R"({"registry_id":"r","state":"some_future_state"})", "unknown");
    expect(R"({"registry_id":"r","state":"unknown","provisioning":{"step":"done"}})", "unknown");
    expect(R"({"registry_id":"r","state":"unknown","provisioning":{"step":"some_future_step"}})", "unknown");

    std::printf("%d passed, %d failed\n", passes, fails);
    return fails == 0 ? 0 : 1;
}
