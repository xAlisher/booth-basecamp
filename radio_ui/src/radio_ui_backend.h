#pragma once

#include "rep_radio_ui_source.h"          // generated from src/radio_ui.rep
#include "logos_ui_plugin_context.h"       // LogosUiPluginContext + modules()

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>

// radio_ui backend (#40) — universal ui_qml. Thin forwarder: SLOTs → modules().radio_module.*,
// and an async poll mirrors radio_module's JSON state into the PROPs the QML binds to.
// Mutators that spawn subprocesses (startStream→MediaMTX, regenerateOnion→tor) are fire-and-forget
// to avoid the ui-host sync-call deadlock (receiver#20 / basecamp-skills
// universal-modules-sync-call-deadlocks-ui-host).
class RadioUiBackend : public RadioUiSimpleSource, public LogosUiPluginContext
{
    Q_OBJECT
public:
    explicit RadioUiBackend(QObject* parent = nullptr);

public slots:
    QString startStream(QString configJson) override;   // by-value override (rep-slot-byvalue-override)
    QString connectKeycard(QString privHex) override;    // #24 forward the card-derived key → keycardFingerprint
    QString saveIdentityTier(int idx) override;          // #8 persist the identity dropdown selection
    QString stopStream() override;
    QString regenerateKey() override;
    QString regenerateOnion() override;
    QString checkDeps() override;                        // #53 re-run broadcast-helper detection → refresh depsJson
    QString setPlaylist(QString playlistJson) override;  // #87 playlist source
    QString playlistNext() override;
    QString playlistPause(bool paused) override;
    QString setNowPlaying(QString text) override;

protected:
    void onContextReady() override;                       // modules() live

private:
    void poll();                                          // async getters → PROPs
    void publishDeps();   // #53 detect mediamtx/tor/ffplay/torsocks on PATH → depsJson
    void askModuleHelpers();   // #91 radio_module's own view (bundled helpers) → depsJson when all resolve
    void applyStreamStatus(const QString& json);
    void applyDeliveryStatus(const QString& json);
    void applyStreamCard(const QString& json);
    // RLN badge (same logic as Receiver, which shares this Basecamp's delivery node): read
    // delivery_module.rlnState + rln_module.get_membership_state (strictly read-only: never createNode/start
    // for this, never register or fund) and publish rlnJson.
    void refreshRln();
    void readRlnMemberships(const QJsonObject& rlnState);
    void publishRln(const QVariantMap& relay, const QVariantMap& mix);
    qint64 rlnTryingFor(const QString& registryId, const QVariantMap& row);
    QVariantMap rlnHoldNoMembership(const QString& registryId, const QVariantMap& row);

    QTimer* m_poll = nullptr;
    // RLN badge poll: one read in flight at a time; when this app first saw each registry delegating.
    QTimer* m_rlnTimer = nullptr;
    bool    m_rlnInFlight = false;
    qint64  m_rlnStartedMs = 0;   // when the read in flight started (a lost reply frees the poll after a cap)
    quint64 m_rlnGen = 0;         // the read in flight; a reply from an abandoned read is dropped
    QString m_rlnLastState;
    QHash<QString, qint64> m_rlnDelegatingSinceMs;
    QHash<QString, qint64> m_rlnNoneSinceMs;   // when each registry first read "No membership" (the 60 s hold)
};
