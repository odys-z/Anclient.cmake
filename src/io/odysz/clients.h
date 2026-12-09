#pragma once

#include <thread>
#include <string>
#include <cpr/cpr.h>

#include <io/odysz/common.h>
#include <io/odysz/reflect.h>
#include <io/odysz/jprotocol.h>
#include <io/odysz/semantier.h>
#include <io/odysz/semantic/x.h>
#include <io/odysz/transact/x.h>

#include "io/odysz/gen/semantier.hpp"
#include "io/odysz/gen/doctier.hpp"

using namespace cpr;

namespace anson {

struct connect_state {
    inline static const string online = "online";
    inline static const string offline = "offline";
    inline static const string login_failed = "x-login";
    string synlink;

    /** Not maintainced for now (0.1.0) */
    string ipclink;

    /** Not used for now (0.1.0) */
    string registlink;

    /** Synodes in domain. A future desing */
    vector<string> synlinks;
};

using OnLink = std::function<void(connect_state)>;

/**
 * Codes of DocsException, the coded rejections of regist_login(), replied with MsgCode::ext.
 * Same as java io.odysz.semantic.tier.docs.DocsException, since semantic.jserv 1.6.2.
 */
struct DocsExcode {
    inline static const int Succeed = 0;
    inline static const int IOError = 90;
    inline static const int SemanticsError = 91;
    inline static const int Duplicate = 99;

    /** Reasons: none. The client is too old for the synode: the user must upgrade the app. */
    inline static const int UpgradeClient = 80;
    /** Reasons: [device id, synode0]. The device is registered at synode0, not synchronized
     * to this synode yet. Try later, or log in to synode0. */
    inline static const int DeviceNotSynced = 81;
    /** Reasons: [device id, domain]. The device id is unknown to the domain. The client may
     * register the device as a new one, on the user's choice. */
    inline static const int DeviceUnknown = 82;
    /** Reasons: [device name, org]. The device name is used by another user of the org. */
    inline static const int DevnameUsed = 83;
};

class SessionClient {

    // bool stoplink;

	string syncFlag;

	int msInterval{};

    const OnLink synlink_flipped;
    const OnError beat_err;

    std::jthread beat_thread;

public:
    // Owns a std::jthread: non-copyable by design.
    SessionClient(const SessionClient&) = delete;
    SessionClient& operator=(const SessionClient&) = delete;

    bool heartbeating = false;

    /**
     * @brief jserv with jprotocol instance.
     * A client has it's own protocol knowledge, rather than share protocol semantics across links.
     */
    JServUrl jserv;

    AnsonHeader header;

    SessionInf ssInf;

    /**
     * The profile replied by regist_login(), e.g. a DocProfile at a synode, or null.
     * @since 0.1.? (anson.cmake 0.1.6, polymorphism)
     */
    shared_ptr<JProfile> profile;

    SessionClient(const JServUrl &jserv, const OnLink& heartbeating, const OnError& heartbroken)
        : jserv(jserv), synlink_flipped(heartbeating), beat_err(heartbroken) { }

    AnsonHeader Header() {
        if (LangExt::isblank(header.ssid)) {
            header = AnsonHeader{ssInf.uid, ssInf.ssid, ssInf.ssToken};
        }
        return header;
    }

    SessionClient* setjserv(const string& url) {
        jserv.force_update_protocol(url);
        anlog("Now jserv: "s + jserv.jserv());
        return this;
    }

    template<typename Rp, typename R>
    static Rp& commit(const JsonOpt* ctx_ptr, const JServUrl &jserv, const AnsonMsg<R> &req, const OnError &err, bool verbose = false) {

        std::stringstream ss;
        req.toBlock(ss, *ctx_ptr); // FIXME performance problem

        stringstream ssview = std::move(ss);

        string url{std::format("{}/{}", jserv.jserv(), req.port.url())};
        anlog(url);

        cpr::Response r = cpr::Post(
            cpr::Timeout(6 * 1000),
            cpr::Url{url},
            cpr::Proxies{{"https", ""}, {"http", ""}},
            cpr::Verbose{verbose},
            cpr::Body{std::move(ssview.str())},
            cpr::Header{
                {"Content-Type", "html/text"},
                {"Content-Type", "application/json"},
                {"User-Agent", "Mozilla/5.0 (Anclient.cmake)"}}
        );

        AnsonMsg<Rp> *resp = new AnsonMsg<Rp>{ctx_ptr};

        if (r.status_code == 201 || r.status_code == 200) { // 201 is 'Created'
            std::cout << "commit(): Success!" << std::endl;
            std::cout << "Response from server: " << r.text << std::endl;

            bool result = Anson::from_json(r.text, *resp, ctx_ptr);

            if (!result) {
                resp->Code(MsgCode::Code::exGeneral);
                if(resp->body_size() == 0)
                    resp->Body(Rp()); // managed by shared_ptr
                resp->body[0]->msg("Parsing response failed: " + r.text);
                err(MsgCode::Code::exGeneral, r.error.message + "\n" + r.text, {});
                // throw SemanticException(resp->Body().m);
                throw SemanticException("jserv: {}, act: {}, code: {}, msg: {}",
                    url, req.Body().a, "exGeneral", resp->Body().m);
            }
            else if (resp->code != MsgCode::Code::ok) {
                err(resp->code, {resp->Body().m}, {});
                throw SemanticException("jserv: {}, act: {}, code: {}, msg: {}",
                    url, req.Body().a, MsgCode::to_string(resp->code), resp->Body().m);
            }
            return resp->Body();
        } else {
            std::cerr << "Error - Clients::commit(): " << r.status_code << " - " << r.error.message << std::endl;
            resp->Code(MsgCode::Code::exIo);
            if(resp->body_size() == 0)
                resp->Body(Rp());
            resp->body[0]->msg(r.error.message);
            err(MsgCode::Code::exIo, r.error.message, {});

            // throw std::system_error(std::make_error_code(std::errc::host_unreachable), resp->Body().m);
            // throw AnsonException(resp->Body().m);
            throw SemanticException("jserv: {}, act: {}, code: {}, msg: {}",
                url, req.Body().a, "exIo", resp->Body().m);
        }
    }

    template<typename Rp, typename R>
    Rp& commit(const AnsonMsg<R> &req, const OnError &err, bool if_verbose = false) {
        return SessionClient::commit<Rp, R>(jserv.jprotocol.ctx, jserv, req, err, if_verbose);
    }

    inline static void format_sessionReq(AnSessionReq &req, const string uid, const string & pswd, const string &device);

    /**
     * Your session client must initialized with jserv: SessionClient client{jserv}
     */
    inline void loginWithUri(const string uri, const string uid,
                             const string pswd, const string device, OnError err) ;

    /**
     * Logs in a client device with AnSessionReq::A::registLogin, the c++ version of java's
     * SessionClient.loginAct(..., AnSessionReq.A.registLogin, ...), see Clients.asyRegistLogin().
     *
     * The synode finds, restores or registers the device. On success, the device id is in
     * ssInf.device, and the profile, e.g. a DocProfile, in profile.
     *
     * On failure, err is called:
     * - a coded rejection (the server's MsgCode::ext, with a DocsException):
     *   err(MsgCode::Code::ext, "DocsException <code>: <reasons>", {code, reasons...}), see DocsExcode;
     * - otherwise the server's code and message, e.g. MsgCode::Code::exSession, or exIo.
     *
     * The protocol context, jserv.jprotocol.ctx, must have registered the doctier
     * (register_doctier()), for DocProfile and DocsException.
     *
     * @param uri client uri
     * @param device_id can be empty, for a device not registered in this domain yet
     * @param devname can be empty
     * @return true if logged in
     */
    inline bool regist_login(const string& uri, const string& uid, const string& pswd,
                             const string& device_id, const string& devname, const OnError& err) ;

    template<typename T> // T extends AnsonBody
    inline static AnsonMsg<T> userReq(const AnsonHeader& header, const string& uri,
                                      const JavaEnum& port, T& bodyItem, const vector<string>& act = {}) {
        bodyItem.uri = uri;

        AnsonMsg<T>msg{port};
        msg.Header(header).Body(bodyItem);
        msg.header.Act(act);
        return msg;
    }

    template<typename T> // T extends AnsonBody
    AnsonMsg<T> userReq(const string& uri,
        const JavaEnum& port, T& bodyItem, const vector<string>& act = {}) {
        return SessionClient::userReq<T>(header, uri, port, bodyItem, act);
    }

    void stopbeat() {
        // stoplink = true;
        beat_thread.request_stop();
    }

    SessionClient* openLink(const string& clientUri, int msInterv = 60000) noexcept {
        if (!this->jserv.jprotocol.ctx) {
            anerror("*** ERROR *** Cannot open heart link. jserv.jprotocol.ctx is null.");
            return this;
        }

		// link
		syncFlag = "link";
        // stoplink = false;

        HeartBeat beat{clientUri, ssInf.ssid, ssInf.uid};
        AnsonMsg<HeartBeat> beatReq = AnsonMsg<HeartBeat>{Port{jserv.jprotocol.ctx, Port::heartbeat}};
        beatReq .Header(ssInf)
				.Body(beat);
		
		// msInterval = msInterv == null || msInterv.length < 1 ? 60000 : msInterv[0];
        beat_thread = std::jthread([this, beatReq, msInterv](std::stop_token stoken) {
            std::mutex m;
            std::condition_variable_any cv;
            std::stop_callback cb(stoken, [&cv]{ cv.notify_all(); }); // Note: main thread can notify all, but that will expose m & cv to the main thread.

			int failed = 0;
            // while (!stoplink) {
            while (!stoken.stop_requested()) {
                try {
                    AnsonResp resp = commit<AnsonResp>(beatReq, beat_err);
                    anlog(resp.m);
                    if (!heartbeating) {
                        anlog("====================================================== link to synode: turn-on");
                        heartbeating = true;
                        synlink_flipped({.synlink = connect_state::online});
                    }
                }
                catch (SemanticException e) {
                    if (heartbeating) {
                        anlog("------------------------------------------------------ link to synode: down");
                        heartbeating = true;
                        heartbeating = false;
                        synlink_flipped({.synlink = connect_state::offline});
                    }

                    anwarn(e.what());
                }
                catch (runtime_error e) { anerror(e.what()); }

                // std::this_thread::sleep_for(std::chrono::milliseconds(std::max(2000, msInterv)));
                std::unique_lock<std::mutex> lock(m);
                cv.wait_for(lock, std::chrono::milliseconds(std::max(2000, msInterv)),
                            [&stoken]{ return stoken.stop_requested(); });
            }
            heartbeating = false;
		});
        // beat_thread.detach();
		
        return this;
    }
};

class InsecureClient : public SessionClient {
public:
    InsecureClient(const JServUrl &jserv)
        : SessionClient(jserv, [](connect_state){}, [](MsgCode, const string&, const vector<string>&){}) {}
};

class Clients {
    // const JProtocol* protocol;

public:
    inline static bool if_verbose;

    inline static OnError err = [] (MsgCode c, const string& m, const vector<string>& args) {
        anerror(format("code: {}, msg:\n{}", MsgCode::to_string(c.valeur), m));
        anerror(args);
    };

    /**
     * @brief pingLess Ping without session.
     * @param jsert jserv-root, this is required since java 1.5.17, for instance-wise referencing.
     * @param uri
     * @param msg
     * @param err
     * @return response
     * @issue The server siede, echo-tier, cannot return resp.body.data of type map<string, list<string/VarType.
     */
    inline static AnsonResp pingLess(const JServUrl &jserv,
            const string &uri, const string &msg, OnError err=Clients::err, const string a = EchoReq::A::inet) {

        EchoReq req;
        req.echo = msg;
        req.a = a;
        anlog("[Clinet.pingLess.body] "s + req.toBlock(*jserv.jprotocol.ctx));

        AnsonMsg<EchoReq> anmsg(Port(jserv.jprotocol.ctx, Port::echo), req);

        anlog(std::format("[Clinet.pingLess Msg] port {} [{}]", anmsg.port.valof(), anmsg.port.url()));

        InsecureClient client{jserv};
        return client.commit<AnsonResp>(anmsg, err, if_verbose);
    }
};

inline void SessionClient::loginWithUri(const string uri, const string uid,
                    const string pswd, const string device, OnError err) {

    AnSessionReq req{};
    req.uri = uri;

    format_sessionReq(req, uid, pswd, device);

    AnsonMsg<AnSessionReq> msg{Port{jserv.jprotocol.ctx, Port::session}};
    msg.Body(req);

    AnSessionResp &rply = commit<AnSessionResp>(msg, err);

    this->ssInf = rply.ssInf;
    andebug(std::format("{}: {}", ssInf.ssid, ssInf.ssToken));

    string ssToken = AESHelper2::repackSessionToken(ssInf.ssToken, pswd, uid);
    ssInf.ssToken = ssToken;
}

inline bool SessionClient::regist_login(const string& uri, const string& uid, const string& pswd,
                    const string& device_id, const string& devname, const OnError& err) {
    AnSessionReq req{};
    req.uri = uri;
    format_sessionReq(req, uid, pswd, device_id);
    req.a = AnSessionReq::A::registLogin;
    req.devname = devname;

    AnsonMsg<AnSessionReq> msg{Port{jserv.jprotocol.ctx, Port::session}};
    msg.Body(req);

    // commit() reports to its err, then throws: keep the code and message for decoding
    MsgCode::Code code = MsgCode::Code::ok;
    string m;
    OnError keep = [&code, &m](MsgCode::Code c, const string msg, const vector<string>&) {
        code = c;
        m = msg;
    };

    try {
        AnSessionResp &rply = commit<AnSessionResp>(msg, keep);

        ssInf = rply.ssInf;
        profile = rply.profile;
        ssInf.ssToken = AESHelper2::repackSessionToken(ssInf.ssToken, pswd, uid);
        header = {};
        return true;
    }
    catch (const std::exception& e) {
        if (code == MsgCode::Code::ext) {
            // e.g. {"type": "io.odysz.semantic.tier.docs.DocsException", "excode": 82, "reasons": ["X0001", "zsu"]}
            DocsException x;
            if (Anson::from_json(m, x, jserv.jprotocol.ctx)) {
                vector<string> args{std::to_string(x.excode)};
                args.insert(args.end(), x.reasons.begin(), x.reasons.end());

                string reasons;
                for (const auto& r : x.reasons)
                    reasons += (reasons.empty() ? "" : ", ") + r;
                err(MsgCode::Code::ext, std::format("DocsException {}: {}", x.excode, reasons), args);
                return false;
            }
            anwarn("regist_login(): Cannot decode the rejection: "s + m);
        }

        if (code == MsgCode::Code::ok)
            err(MsgCode::Code::exGeneral, e.what(), {});
        else
            err(code, m, {});
        return false;
    }
}

inline void SessionClient::format_sessionReq(AnSessionReq &req, const string uid,
                    const string & pswd, const string &device) {
    req.a = AnSessionReq::A::login;
    req.uid = uid;

    vector<unsigned char>iv = AESHelper2::getRandom();
    req.token = AESHelper2::encrypt(uid, pswd, iv);
    req.iv = AESHelper2::encode64(iv);
    req.deviceId = device;
}
}
