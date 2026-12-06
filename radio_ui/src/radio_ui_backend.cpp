#include "radio_ui_backend.h"
#include "logos_sdk.h"        // generated: modules().radio_module (Qt-typed)
#include "logos_types.h"
#include "rln_status.h"       // RLN badge: rows per registry + the header badge (same as Receiver)

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <memory>

namespace {
// RLN badge poll: the same cadence and limits as Receiver, so both show the same state.
constexpr int    kRlnRefreshMs    = 10000;      // RLN badge poll
constexpr int    kRlnMembershipMs = 95 * 1000;  // rln_module answers get_membership_state within 90 s
constexpr int    kRlnDeliveryMs   = 15 * 1000;  // delivery_module's reads are local
constexpr qint64 kRlnStuckMs      = 120 * 1000; // a read with no reply by then is abandoned

// ui-host child stderr is swallowed (basecamp#163) — trail to a file for headless diagnosis.
void diag(const QString& m) {
    QFile f(QStringLiteral("/tmp/radio-diag.log"));
    if (f.open(QIODevice::Append | QIODevice::WriteOnly)) {
        f.write((QDateTime::currentDateTime().toString("HH:mm:ss.zzz") + "  " + m + "\n").toUtf8());
        f.close();
    }
}
QJsonObject parseObj(const QString& json) { return QJsonDocument::fromJson(json.toUtf8()).object(); }

// #53 Resolve a broadcast helper: env override → bare name on PATH (mirrors radio_module's resolveBin +
// its RADIO_*_BIN override names, so detection matches what radio_module actually spawns).
QString resolveBin(const QString& name, const char* envVar) {
    const QString env = qEnvironmentVariable(envVar);
    return env.isEmpty() ? name : env;
}
}

RadioUiBackend::RadioUiBackend(QObject* parent)
    : RadioUiSimpleSource(parent)
{
    // #8 restore the last-selected identity tier (no IPC — safe in the constructor).
    QSettings s{QStringLiteral("logos"), QStringLiteral("radio_ui")};
    setIdentityTier(qBound(0, s.value(QStringLiteral("identityTier"), 1).toInt(), 2));
    publishDeps();   // #53 preflight the broadcast helpers so the welcome card is correct on first paint
}

QString RadioUiBackend::checkDeps()
{
    publishDeps();
    askModuleHelpers();
    return QStringLiteral("{\"ok\":true}");   // Re-check just refreshes the depsJson PROP the card binds to
}

// #53 Detect the external broadcast helpers on PATH and publish the JSON the first-launch card reads.
// radio_module spawns mediamtx (stream server), tor (onion host), ffplay + torsocks (listen-back preview).
// Honors the RADIO_*_BIN overrides (absolute path counts as present iff it exists+executable, else PATH).
// Key wrinkle: **mediamtx is not an apt package** → Linux install splits into an apt line + a mediamtx line
// (nix/release); macOS `brew` has all of them. We never auto-install.
void RadioUiBackend::publishDeps()
{
    struct Req { const char* bin; const char* env; const char* pkg; };
#ifdef __APPLE__
    const QString os = QStringLiteral("macos");
    const QList<Req> reqs = {   // no torsocks on mac (SIP); radio_module has no mac privoxy branch
        { "mediamtx", "RADIO_MEDIAMTX_BIN", "mediamtx" },
        { "tor",      "RADIO_TOR_BIN",      "tor"      },
        { "ffmpeg",   "RADIO_FFMPEG_BIN",   "ffmpeg"   },   // #86 playlist source (ffprobe ships with it)
    };
#else
    const QString os = QStringLiteral("linux");
    const QList<Req> reqs = {
        { "mediamtx", "RADIO_MEDIAMTX_BIN", "mediamtx" },   // NOT in apt
        { "tor",      "RADIO_TOR_BIN",      "tor"      },
        { "ffmpeg",   "RADIO_FFMPEG_BIN",   "ffmpeg"   },   // #86 playlist source (ffprobe ships with it)
        { "torsocks", "RADIO_TORSOCKS_BIN", "torsocks" },
    };
#endif

    // #57 probe known install dirs even OFF the (minimal) GUI PATH → distinguish installed-but-invisible
    // from truly-missing (same as receiver-basecamp#57).
#ifdef __APPLE__
    const QStringList probeDirs = {
        QStringLiteral("/opt/homebrew/bin"), QStringLiteral("/opt/homebrew/sbin"),
        QStringLiteral("/usr/local/bin"),    QStringLiteral("/usr/local/sbin"),
        QDir::homePath() + QStringLiteral("/.nix-profile/bin"),
    };
#else
    const QStringList probeDirs = {
        QStringLiteral("/usr/bin"), QStringLiteral("/usr/local/bin"), QStringLiteral("/usr/local/sbin"),
        QDir::homePath() + QStringLiteral("/.nix-profile/bin"),
        QStringLiteral("/run/current-system/sw/bin"), QStringLiteral("/snap/bin"),
    };
#endif
    auto findInDirs = [&](const QString& name) -> QString {
        for (const QString& d : probeDirs) {
            const QFileInfo fi(d + QLatin1Char('/') + name);
            if (fi.exists() && fi.isExecutable()) return fi.absoluteFilePath();
        }
        return QString();
    };

    QString pkgMgr;
#ifdef __APPLE__
    if (QFileInfo::exists(QStringLiteral("/opt/homebrew/bin/brew"))
        || QFileInfo::exists(QStringLiteral("/usr/local/bin/brew")))               pkgMgr = QStringLiteral("brew");
    else if (QFileInfo::exists(QDir::homePath() + QStringLiteral("/.nix-profile"))
        || !QStandardPaths::findExecutable(QStringLiteral("nix")).isEmpty())        pkgMgr = QStringLiteral("nix");
    else                                                                           pkgMgr = QStringLiteral("none");
#else
    if (!QStandardPaths::findExecutable(QStringLiteral("apt")).isEmpty()
        || !QStandardPaths::findExecutable(QStringLiteral("apt-get")).isEmpty())    pkgMgr = QStringLiteral("apt");
    else if (!QStandardPaths::findExecutable(QStringLiteral("dnf")).isEmpty())      pkgMgr = QStringLiteral("dnf");
    else if (!QStandardPaths::findExecutable(QStringLiteral("pacman")).isEmpty())   pkgMgr = QStringLiteral("pacman");
    else                                                                           pkgMgr = QStringLiteral("apt");
#endif

    QJsonArray items;
    QStringList missingPkgs;
    QStringList setenvLines;
    bool mediamtxMissing = false, ok = true, needsRelaunch = false;

    for (const Req& r : reqs) {
        const QString name = QString::fromLatin1(r.bin);
        const QString envOverride = qEnvironmentVariable(r.env);
        QString state, path;

        if (!envOverride.isEmpty() && QFileInfo(envOverride).isAbsolute()) {
            const QFileInfo fi(envOverride);
            if (fi.exists() && fi.isExecutable()) { state = QStringLiteral("present"); path = fi.absoluteFilePath(); }
            else                                    state = QStringLiteral("missing");
        }
        if (state.isEmpty()) {
            const QString onPath = QStandardPaths::findExecutable(name);
            if (!onPath.isEmpty()) { state = QStringLiteral("present"); path = onPath; }
            else {
                // radio_module ≥ 0.2.0 probes these same install dirs itself (#88), so a tool that is only
                // off PATH (Homebrew on macOS) works as-is: no launchctl setenv, no relaunch.
                const QString off = findInDirs(name);
                if (!off.isEmpty()) { state = QStringLiteral("present"); path = off; }
                else                  state = QStringLiteral("missing");
            }
        }

        QJsonObject o;
        o.insert(QStringLiteral("name"),  name);
        o.insert(QStringLiteral("state"), state);
        if (!path.isEmpty()) o.insert(QStringLiteral("path"), path);

        if (state == QLatin1String("found_offpath")) {
#ifdef __APPLE__
            const QString cmd = QStringLiteral("launchctl setenv %1 %2").arg(QString::fromLatin1(r.env), path);
#else
            const QString cmd = QStringLiteral("export %1=%2").arg(QString::fromLatin1(r.env), path);
#endif
            o.insert(QStringLiteral("setenvCmd"), cmd);
            setenvLines << cmd;
            needsRelaunch = true; ok = false;
        } else if (state == QLatin1String("missing")) {
            const QString pkg = QString::fromLatin1(r.pkg);
            o.insert(QStringLiteral("pkg"), pkg);
            if (QLatin1String(r.bin) == QLatin1String("mediamtx")) mediamtxMissing = true;
            if (!missingPkgs.contains(pkg)) missingPkgs.append(pkg);
            ok = false;
        }
        items.append(o);
    }

    // install command for the truly-missing helpers (mediamtx is NOT in apt → split on Linux)
    QString installCmd;
    if (!missingPkgs.isEmpty()) {
#ifdef __APPLE__
        const QString pkgs = missingPkgs.join(QLatin1Char(' '));
        if (pkgMgr == QLatin1String("brew"))      installCmd = QStringLiteral("brew install ") + pkgs;   // brew has mediamtx
        else if (pkgMgr == QLatin1String("nix")) {
            QStringList nixed; for (const QString& p : missingPkgs) nixed << (QStringLiteral("nixpkgs#") + p);
            installCmd = QStringLiteral("nix profile install ") + nixed.join(QLatin1Char(' '));
        }
        else installCmd = QStringLiteral("# install Homebrew from https://brew.sh, then:\nbrew install ") + pkgs;
#else
        QStringList aptPkgs = missingPkgs; aptPkgs.removeAll(QStringLiteral("mediamtx"));   // not in apt
        QStringList lines;
        if (!aptPkgs.isEmpty()) {
            const QString pkgs = aptPkgs.join(QLatin1Char(' '));
            if (pkgMgr == QLatin1String("dnf"))         lines << (QStringLiteral("sudo dnf install -y ") + pkgs);
            else if (pkgMgr == QLatin1String("pacman")) lines << (QStringLiteral("sudo pacman -S --noconfirm ") + pkgs);
            else                                        lines << (QStringLiteral("sudo apt install -y ") + pkgs);
        }
        if (mediamtxMissing)
            lines << QStringLiteral("nix profile install nixpkgs#mediamtx   # not in apt — or grab the release binary");
        installCmd = lines.join(QLatin1Char('\n'));
#endif
    }

    QJsonObject rootObj;
    rootObj.insert(QStringLiteral("ok"),            ok);
    rootObj.insert(QStringLiteral("os"),            os);
    rootObj.insert(QStringLiteral("pkgMgr"),        pkgMgr);
    rootObj.insert(QStringLiteral("items"),         items);
    rootObj.insert(QStringLiteral("installCmd"),    installCmd);
    rootObj.insert(QStringLiteral("setenvBlock"),   setenvLines.join(QLatin1Char('\n')));
    rootObj.insert(QStringLiteral("needsRelaunch"), needsRelaunch);
    const QString json = QString::fromUtf8(QJsonDocument(rootObj).toJson(QJsonDocument::Compact));
    diag(QStringLiteral("publishDeps -> %1").arg(json));
    setDepsJson(json);
}

QString RadioUiBackend::saveIdentityTier(int idx)
{
    idx = qBound(0, idx, 2);
    QSettings{QStringLiteral("logos"), QStringLiteral("radio_ui")}.setValue(QStringLiteral("identityTier"), idx);
    setIdentityTier(idx);   // the generated PROP setter — updates the PROP the QML binds to
    return QStringLiteral("{\"ok\":true}");
}

void RadioUiBackend::onContextReady()
{
    diag(QStringLiteral("onContextReady: modules() wired"));
    publishDeps();   // #53 re-publish now the QML replica is connected (ctor-time set can precede remoting — receiver#55)
    askModuleHelpers();   // #91 radio_module knows what it will actually spawn (bundled helpers included)
    m_poll = new QTimer(this);
    m_poll->setInterval(1500);
    QObject::connect(m_poll, &QTimer::timeout, this, &RadioUiBackend::poll);
    m_poll->start();
    poll();
    // RLN badge: first read after one interval (the node may still be coming up), then every 10 s.
    m_rlnTimer = new QTimer(this);
    m_rlnTimer->setInterval(kRlnRefreshMs);
    QObject::connect(m_rlnTimer, &QTimer::timeout, this, &RadioUiBackend::refreshRln);
    m_rlnTimer->start();
}

void RadioUiBackend::poll()
{
    if (!isContextReady()) return;
    // Async getters — radio_module is a running core with quick getters, so the reply should fire
    // (unlike receiver's reply-gated createNode). If it doesn't, switch to a side channel (fork-tree).
    modules().radio_module.getDeliveryStatusAsync(
        [this](QString s){ static int n=0; if (n++ < 3) diag(QStringLiteral("getDeliveryStatus reply #%1: %2").arg(n).arg(s.left(60))); applyDeliveryStatus(s); }, Timeout());
    modules().radio_module.getStreamStatusAsync(
        [this](QString s){ static int m=0; if (m++ < 3) diag(QStringLiteral("getStreamStatus reply #%1: %2").arg(m).arg(s.left(60))); applyStreamStatus(s); }, Timeout());
    modules().radio_module.getStreamCardAsync(
        [this](QString s){ applyStreamCard(s); }, Timeout());
    modules().radio_module.getPlaylistStateAsync(          // #87 cheap getter; drives the playlist panel
        [this](QString s){ if (s != playlistJson()) setPlaylistJson(s); }, Timeout());
}

void RadioUiBackend::applyDeliveryStatus(const QString& json)
{
    const QJsonObject o = parseObj(json);
    if (!o.value(QStringLiteral("ok")).toBool(true)) return;
    if (o.contains(QStringLiteral("state"))) setDeliveryState(o.value(QStringLiteral("state")).toString());
}

void RadioUiBackend::applyStreamStatus(const QString& json)
{
    const QJsonObject o = parseObj(json);
    if (o.contains(QStringLiteral("state")))      setStreamState(o.value(QStringLiteral("state")).toString());
    if (o.contains(QStringLiteral("privacy")))    setStreamPrivacy(o.value(QStringLiteral("privacy")).toString());
    if (o.contains(QStringLiteral("onion")))      setOnionAddr(o.value(QStringLiteral("onion")).toString());
    if (o.contains(QStringLiteral("onionReady"))) setOnionReady(o.value(QStringLiteral("onionReady")).toBool());
    setOnionError(o.value(QStringLiteral("onionError")).toString());
    // #98 delivery >= 0.4 refuses an announce outright (e.g. the RLN membership isn't active yet). Say so once
    // per change instead of leaving a "live" station that nobody can discover.
    static QString lastAnnounceError;
    const QString ae = o.value(QStringLiteral("announceError")).toString();
    if (ae != lastAnnounceError) {
        lastAnnounceError = ae;
        emit activity(ae.isEmpty() ? QStringLiteral("Announcing to listeners")
                                   : QStringLiteral("Not announcing yet: ") + ae);
    }
}

void RadioUiBackend::applyStreamCard(const QString& json)
{
    const QJsonObject o = parseObj(json);
    // getStreamCard returns {ok:false} when there's no live card → clear; else the card JSON drives the UI.
    setStreamCardJson(o.value(QStringLiteral("ok")).toBool(false) ? json : QString());
}

// ── mutators: fire-and-forget (SLOT returns immediately; state lands via the poll PROPs) ──────────
QString RadioUiBackend::connectKeycard(QString privHex)
{
    if (!isContextReady()) return QStringLiteral("{\"ok\":false,\"error\":\"context_not_ready\"}");
    modules().radio_module.connectKeycardAsync(privHex, [this](QString r) {
        const QJsonObject o = QJsonDocument::fromJson(r.toUtf8()).object();
        if (o.value(QStringLiteral("ok")).toBool()) {
            setKeycardFingerprint(o.value(QStringLiteral("fingerprint")).toString());
            emit activity(QStringLiteral("Keycard linked · ") + keycardFingerprint());
        } else {
            setKeycardFingerprint(QString());
            emit activity(QStringLiteral("Keycard connect failed — unlock the card, then try again"));
        }
    }, Timeout());
    return QStringLiteral("{\"ok\":true}");
}

QString RadioUiBackend::startStream(QString configJson)
{
    if (!isContextReady()) return QStringLiteral("{\"ok\":false,\"error\":\"context_not_ready\"}");
    diag(QStringLiteral("startStream: fire-and-forget (spawns MediaMTX)"));
    modules().radio_module.startStreamAsync(configJson,
        [this](QString r){
            diag(QStringLiteral("startStream cb fired: %1").arg(r.left(120)));
            const QJsonObject o = QJsonDocument::fromJson(r.toUtf8()).object();
            if (o.value(QStringLiteral("ok")).toBool()) { setLastError(QString()); emit activity(QStringLiteral("Stream started")); return; }
            const QString e = o.value(QStringLiteral("error")).toString(QStringLiteral("unknown"));
            setLastError(e);
            emit activity(e == QLatin1String("playlist_empty")   ? QStringLiteral("Couldn't start: the playlist has no playable audio files")
                        : e == QLatin1String("ffmpeg_not_found") ? QStringLiteral("Couldn't start: ffmpeg isn't installed (see the tools card)")
                        : QStringLiteral("Couldn't start: ") + e);
        }, Timeout());
    emit activity(QStringLiteral("Starting stream…"));
    return QStringLiteral("{\"ok\":true}");
}

QString RadioUiBackend::stopStream()
{
    if (!isContextReady()) return QStringLiteral("{\"ok\":false,\"error\":\"context_not_ready\"}");
    modules().radio_module.stopStreamAsync([](QString){ }, Timeout());
    setStreamCardJson(QString());
    emit activity(QStringLiteral("Stream stopped"));
    return QStringLiteral("{\"ok\":true}");
}

QString RadioUiBackend::regenerateKey()
{
    if (!isContextReady()) return QStringLiteral("{\"ok\":false,\"error\":\"context_not_ready\"}");
    modules().radio_module.regenerateKeyAsync(
        [this](QString){ emit activity(QStringLiteral("Stream key rotated — re-enter it in OBS")); }, Timeout());
    return QStringLiteral("{\"ok\":true}");
}

QString RadioUiBackend::regenerateOnion()
{
    if (!isContextReady()) return QStringLiteral("{\"ok\":false,\"error\":\"context_not_ready\"}");
    diag(QStringLiteral("regenerateOnion: fire-and-forget (spawns tor)"));
    modules().radio_module.regenerateOnionAsync(
        [this](QString){ emit activity(QStringLiteral("Rotating Tor address — listeners will rediscover")); }, Timeout());
    setOnionReady(false); setOnionAddr(QString());
    return QStringLiteral("{\"ok\":true}");
}

// ── #87 playlist source: forwarders (quick, no subprocess spawn on the UI's path except setPlaylist → decoders,
//    which radio_module does asynchronously) ─────────────────────────────────────────────────────────────
QString RadioUiBackend::setPlaylist(QString playlistJson)
{
    if (!isContextReady()) return QStringLiteral("{\"ok\":false,\"error\":\"context_not_ready\"}");
    modules().radio_module.setPlaylistAsync(playlistJson, [this](QString r) {
        const QJsonObject o = QJsonDocument::fromJson(r.toUtf8()).object();
        emit activity(o.value(QStringLiteral("ok")).toBool()
                      ? QStringLiteral("Playlist updated · %1 tracks").arg(o.value(QStringLiteral("count")).toInt())
                      : QStringLiteral("Playlist has no playable audio files"));
        poll();
    }, Timeout());
    return QStringLiteral("{\"ok\":true}");
}

QString RadioUiBackend::playlistNext()
{
    if (!isContextReady()) return QStringLiteral("{\"ok\":false,\"error\":\"context_not_ready\"}");
    modules().radio_module.playlistNextAsync([this](QString s){ setPlaylistJson(s); }, Timeout());
    return QStringLiteral("{\"ok\":true}");
}

QString RadioUiBackend::playlistPause(bool paused)
{
    if (!isContextReady()) return QStringLiteral("{\"ok\":false,\"error\":\"context_not_ready\"}");
    modules().radio_module.playlistPauseAsync(paused, [this](QString s){ setPlaylistJson(s); }, Timeout());
    emit activity(paused ? QStringLiteral("Playlist paused — listeners hear silence, the stream stays up")
                         : QStringLiteral("Playlist resumed"));
    return QStringLiteral("{\"ok\":true}");
}

QString RadioUiBackend::setNowPlaying(QString text)
{
    if (!isContextReady()) return QStringLiteral("{\"ok\":false,\"error\":\"context_not_ready\"}");
    modules().radio_module.setNowPlayingAsync(text, [this, text](QString){
        emit activity(text.trimmed().isEmpty() ? QStringLiteral("Now playing: back to the track titles")
                                               : QStringLiteral("Now playing set: ") + text.trimmed());
        poll();
    }, Timeout());
    return QStringLiteral("{\"ok\":true}");
}

// #91 radio_module ≥ 0.2.0 ships mediamtx/tor/ffmpeg/ffprobe inside its .lgx, which the local PATH probe in
// publishDeps() can't see. Ask the module where each helper resolves; if all resolve, the card has nothing to
// say. An older module (no checkHelpers) just times out and the local detection stays in charge.
void RadioUiBackend::askModuleHelpers()
{
    if (!isContextReady()) return;
    modules().radio_module.checkHelpersAsync([this](QString r) {
        const QJsonObject o = QJsonDocument::fromJson(r.toUtf8()).object();
        diag(QStringLiteral("checkHelpers -> %1").arg(r.left(300)));
        if (!o.value(QStringLiteral("ok")).toBool()) return;   // something missing: keep the install guidance
        QJsonArray items;
        for (const QJsonValue& v : o.value(QStringLiteral("items")).toArray()) {
            const QJsonObject h = v.toObject();
            items.append(QJsonObject{{"name", h.value("name")}, {"state", "present"}, {"path", h.value("path")},
                                     {"source", h.value("source")}});
        }
        const QJsonObject root{{"ok", true}, {"os", QJsonDocument::fromJson(depsJson().toUtf8()).object().value("os")},
                               {"bundled", o.value(QStringLiteral("bundled"))}, {"items", items},
                               {"installCmd", QString()}, {"setenvBlock", QString()}, {"needsRelaunch", false}};
        setDepsJson(QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact)));
    }, Timeout());
}

// RLN badge. Logos Messaging on Testnet v0.4 needs an RLN membership per registry (Relay, Mix); the
// node gets one by itself (an allocator found through discovery, else a funded registration), which can
// take minutes, and until then nothing tells the person why. This reads the two answers that say where it
// is, the same way rln_ui does (src/rln_status.*), and publishes them for the header badge.
// Same code as Receiver's (receiver_ui_backend.cpp, rln-badge aea76ea): Booth and Receiver in one Basecamp
// share one delivery node, so they must read and word it the same way.
// Strictly read-only: no createNode/start from here, nothing registered, nothing funded. A missing
// rln_module (optional dependency), a failed call or an unreadable answer reads as "can't check" (G2).
namespace {
QJsonObject rlnObjectOf(const QVariant& v)
{
    if (v.canConvert<QVariantMap>() && v.typeId() != QMetaType::QString)
        return QJsonObject::fromVariantMap(v.toMap());
    return QJsonDocument::fromJson(v.toString().toUtf8()).object();
}
QString rlnCallError(const logos::CallError& e)
{
    return QString::fromStdString(e.message.empty() ? e.code : e.message);
}
QVariantMap rlnUnreachable(const QString& module, const QString& why)
{
    return {{QStringLiteral("kind"), QString::fromLatin1(rln_status::kUnknown)},
            {QStringLiteral("title"), QStringLiteral("Can't check")},
            {QStringLiteral("detail"), QStringLiteral("Couldn't reach %1: %2").arg(module, why)}};
}
}  // namespace

void RadioUiBackend::refreshRln()
{
    if (!isContextReady()) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_rlnInFlight) {
        if (now - m_rlnStartedMs < kRlnStuckMs) return;
        diag(QStringLiteral("rln: no reply in %1 s, abandoning that read").arg(kRlnStuckMs / 1000));
        const QVariantMap row = rlnUnreachable(QStringLiteral("the messaging node"), QStringLiteral("no answer in 2 min"));
        publishRln(row, row);
    }
    m_rlnInFlight = true;
    m_rlnStartedMs = now;
    const quint64 gen = ++m_rlnGen;
    modules().delivery_module.rlnStateAsyncResult([this, gen](logos::AsyncResult<LogosResult> r) {
        if (gen != m_rlnGen) return;
        if (!r.ok() || !r.value.success) {
            const QVariantMap row = rlnUnreachable(QStringLiteral("the messaging node"),
                                                   !r.ok() ? rlnCallError(r.error) : r.value.error.toString());
            publishRln(row, row);
            return;
        }
        const QJsonObject state = rlnObjectOf(r.value.value);
        if (state.value(QStringLiteral("state")).toString() == QLatin1String("Ready")) {
            readRlnMemberships(state);
            return;
        }
        // Not Ready: is there a node at all? getConnectionStatus fails before createNode has run.
        modules().delivery_module.getConnectionStatusAsyncResult([this, gen, state](logos::AsyncResult<LogosResult> c) {
            if (gen != m_rlnGen) return;
            m_rlnNoneSinceMs.clear();   // not Ready: a later "No membership" starts a new hold
            const bool nodeCreated = c.ok() && c.value.success;
            publishRln(rln_status::rowBeforeQuery(state, rln_status::Registry::Messaging, nodeCreated),
                       rln_status::rowBeforeQuery(state, rln_status::Registry::Mix, nodeCreated));
        }, Timeout(kRlnDeliveryMs));
    }, Timeout(kRlnDeliveryMs));
}

void RadioUiBackend::readRlnMemberships(const QJsonObject& rlnState)
{
    // Both rows are asked in parallel; publish once both answered.
    struct Pending { QVariantMap relay, mix; int left = 2; };
    auto pending = std::make_shared<Pending>();
    const quint64 gen = m_rlnGen;
    auto finish = [this, pending, gen] {
        if (--pending->left == 0 && gen == m_rlnGen) publishRln(pending->relay, pending->mix);
    };
    for (const rln_status::Registry which : {rln_status::Registry::Messaging, rln_status::Registry::Mix}) {
        QVariantMap& slot = which == rln_status::Registry::Messaging ? pending->relay : pending->mix;
        const QVariantMap before = rln_status::rowBeforeQuery(rlnState, which, true);
        if (!before.isEmpty()) { slot = before; finish(); continue; }
        const rln_status::Scope scope = rln_status::scopeFor(rlnState, which);
        modules().rln_module.get_membership_stateAsyncResult(scope.registryId, scope.rlnIdentifier,
            [this, pending, which, scope, finish](logos::AsyncResult<QString> r) {
                QVariantMap& out = which == rln_status::Registry::Messaging ? pending->relay : pending->mix;
                if (!r.ok()) {
                    out = rlnUnreachable(QStringLiteral("the RLN module"), rlnCallError(r.error));
                } else {
                    // Two passes: the first tells whether it is delegating, the second words it with how
                    // long this app has seen that.
                    const QVariantMap first = rln_status::rowFromMembership(r.value, scope.epochSizeSec, 0);
                    out = rln_status::rowFromMembership(r.value, scope.epochSizeSec,
                                                        rlnTryingFor(scope.registryId, first));
                }
                out = rlnHoldNoMembership(scope.registryId, out);
                finish();
            }, Timeout(kRlnMembershipMs));
    }
}

qint64 RadioUiBackend::rlnTryingFor(const QString& registryId, const QVariantMap& row)
{
    if (row.value(QStringLiteral("step")).toString() != QLatin1String("delegating")) {
        m_rlnDelegatingSinceMs.remove(registryId);
        return 0;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 since = m_rlnDelegatingSinceMs.value(registryId, now);
    m_rlnDelegatingSinceMs.insert(registryId, since);
    return (now - since) / 1000;
}

// The node provisions its registries one after another; right after Relay turns active, Mix reads
// "No membership" for ~10 s before its own search starts. Hold that as "Checking" for 60 s from when
// this registry first read it (reset on any other answer), then show it as it is (rln_status).
QVariantMap RadioUiBackend::rlnHoldNoMembership(const QString& registryId, const QVariantMap& row)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 since = rln_status::noMembershipSince(row, m_rlnNoneSinceMs.value(registryId, -1), now);
    if (since < 0) m_rlnNoneSinceMs.remove(registryId);
    else m_rlnNoneSinceMs.insert(registryId, since);
    return rln_status::holdNoMembership(row, since, now);
}

void RadioUiBackend::publishRln(const QVariantMap& relay, const QVariantMap& mix)
{
    m_rlnInFlight = false;
    const QVariantMap badge = rln_status::badge(relay, mix);
    QVariantMap out{{QStringLiteral("badge"), badge},
                    {QStringLiteral("relay"), relay},
                    {QStringLiteral("mix"), mix},
                    {QStringLiteral("checkedAtMs"), static_cast<double>(QDateTime::currentMSecsSinceEpoch())}};
    const QVariantMap shared = rln_status::sharedTopUp(relay, mix);
    if (!shared.isEmpty()) out.insert(QStringLiteral("sharedTopUp"), shared);
    const QString state = badge.value(QStringLiteral("state")).toString();
    if (state != m_rlnLastState) {
        diag(QStringLiteral("rln: %1 (relay: %2 / %3; mix: %4 / %5)").arg(state,
             relay.value(QStringLiteral("kind")).toString(), relay.value(QStringLiteral("detail")).toString().left(120),
             mix.value(QStringLiteral("kind")).toString(), mix.value(QStringLiteral("detail")).toString().left(120)));
        m_rlnLastState = state;
    }
    setRlnJson(QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(out)).toJson(QJsonDocument::Compact)));
}
