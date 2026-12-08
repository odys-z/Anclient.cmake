#pragma once

#include <io/odysz/common.h>

#include "../clients.h"
#include "io/odysz/gen/anclient_settings.hpp"
#include "io/odysz/gen/doctier.hpp"
#include "io/odysz/gen/registry.hpp"

#include <io/odysz/gen/registry.hpp>

namespace anson {

class Semantier {
public:
    std::string mtabl;
};

class Doclientier : public Semantier {
public:
    const AnclientSettings& appsettings;
    const string doctbl;
    const OnError & err;

    SessionClient client;

    /**
     * @brief Doclientier
     * @param doctbl
     * @param sysuri
     * @param synuri
     * @param onheartlink Design Memo: In c++, if this is provide by callback callers of openLink,
     * the onlink call back can be a dangling prointer. So force the constructor requiring it for safety.
     * @param onerr
     */
    Doclientier(const string &doctbl, const AnclientSettings& settings, const JServUrl &jserv, const OnLink& onheartlink, const OnError& onerr)
        : doctbl(doctbl), appsettings(settings), err(onerr), client(jserv, onheartlink, onerr) {
    }

    DocsResp synQueryPathsPage(const PathsPage &page) {
        AnsonHeader header = client.Header();
        header.Act("synclient.cpp", "query", "r/states", "query sync");

        DocsReq req {doctbl, {}, appsettings.synuri};

        req.synuri = appsettings.synuri;
        req.syncingPage = page;
        req.device = Device{page.device, "synode anclient.cmake test", "Ody@test"};
        req.a = DocsReq::A::selectSyncs;

        AnsonMsg<DocsReq> q{Port{client.jserv.jprotocol.ctx, Port::docstier}};
        q.Body(req);
        q.Header(header);

        req.pageInf.size = std::max(1, (int)page.clientPaths.size()); //page.end - page.start;

        DocsResp resp = client.commit<DocsResp>(q, err, true);

        return resp;
    }

    inline Doclientier* loginWithUri(const string& uid, const string& pswd, const string& device, const OnError& err) {
        // this->client.jserv = jserv;
        this->client.loginWithUri(appsettings.sysuri, uid, pswd, device, err);
        return this;
    }

    /**
     * Register device to a synode. Must be called after logged in.
     * The java side (0.8.0) will check devname, if not null, will return a device id.
     *
     * @brief asyregist_device
     * @param s
     * @param ok
     * @param err
     */
    [[deprecated("Use regist_login(), which logs in and registers the device in one request.")]]
    void regist_device(const AnclientSettings& s, const string& devname, const OnOk& ok, const OnError& err) {
        // const string devid = s.device;
        // const string devname = devname;
        const string orgid = s.org;
        const string market = s.market_id;
        const string domid = s.domain;
        const string pswd = s.domain_token;

        client.header.Act(s.sysuri, SynDocollPort::docoll, RegistReq::A::queryDomConfig, "query sync");

        DocsReq req;
        req.a = DocsReq::A::registDev;
        req.synuri = s.synuri;
        req.uri = s.synuri;

        // ISSUE AnsonHeader need a "market" field.
        // req.market = market;
        req.device = Device{};
        req.device.devname = devname;

        anlog("Register Device Request\n"s + client.ssInf.toBlock(*client.jserv.jprotocol.ctx));
        AnsonMsg<DocsReq> q = client.userReq(s.sysuri, SynDocollPort{client.jserv.jprotocol.ctx, SynDocollPort::docoll}, req)
                  .Header(client.ssInf);

        try {
            anlog(q.toBlock(*client.jserv.jprotocol.ctx));
            DocsResp resp = client.commit<DocsResp>(q, err);
            andebug("asyquery_domconfig() ok: "s + resp.toBlock(*client.jserv.jprotocol.ctx));
            ok(resp);
        }
        catch (const SemanticException& e) {
            anerror(e.what());
            err(MsgCode::Code::exSemantic, e.what(), {});
        }
        catch (const AnsonException& e) {
            anerror(e.what());
            err(MsgCode::Code::exGeneral, e.what(), {});
        }
        catch (const std::exception& e) {
            anerror(e.what());
            err(MsgCode::Code::exGeneral, e.what(), {});
        }
        catch (...) {
            anerror("Caught unknown exception.");
            err(MsgCode::Code::exGeneral, "Unknown Exception", {});
        }
    }

    /**
     * Logs in the device of the app settings, appsettings.device, with AnSessionReq::A::registLogin,
     * see SessionClient::regist_login(). Replaces regist_device() (registDev of synode 0.8.0),
     * which is deprecated.
     *
     * On success, the device id is in client.ssInf.device, and the profile, e.g. a DocProfile,
     * in client.profile, to be saved by the app per domain.
     *
     * @param devname can be empty, e.g. for a device already registered
     * @return true if logged in
     */
    bool regist_login(const string& uid, const string& pswd, const string& devname, const OnError& err) {
        return client.regist_login(appsettings.sysuri, uid, pswd, appsettings.device, devname, err);
    }
};

class RegistryClient : public SessionClient {
public:
    string market;
    string orgid;
    string orgname;

    string settings_json;
    AnclientSettings& appsettings;

    RegistryClient(AnclientSettings& settings, const JServUrl& jserv, const OnLink& onbeat, const OnError& errctx)
        : SessionClient(jserv, onbeat, errctx), appsettings(settings) {}

    OnError onErr;

    /** A::queryDomConfig */
    void asyquery_orgdoms(const string& org, const OnOk& ok, const OnError& err) {
      std::thread query_thread([this, org, ok, err]() {
        try {
            LangExt::mustnonull(market, "Market ID is empty.");
            LangExt::mustnonull(orgid, "Org / Community is empty.");
            anlog(ssInf.toBlock(*jserv.jprotocol.ctx));
            anlog(jserv.jserv());
            // bringup-link?
            if (LangExt::isblank(ssInf.ssid)) {
                loginWithUri(this->appsettings.sysuri, this->appsettings.centralUid,
                this->appsettings.centralPswd, this->appsettings.device, err);
            }

            if (LangExt::isblank(ssInf.ssid)) {
                anwarn("Cannot login to "s + this->jserv.jserv());
                err(MsgCode::Code::exSession, "Cannot login to "s + this->jserv.jserv(), {});
                return;
            }

            if (!heartbeating) {
                openLink(appsettings.sysuri);
            }

            header.Act(appsettings.sysuri, Centralport::regist, RegistReq::A::queryDomx, "query sync");

            RegistReq req;
            SynodeConfig dict;
            dict.org.orgId = orgid;
            dict.org.orgName = orgname;

            req.a = RegistReq::A::queryDomx;
            req.market = market;
            req.diction = dict;

            anlog("=========================\n"s + ssInf.toBlock(*jserv.jprotocol.ctx));
            AnsonMsg<RegistReq> q = userReq(appsettings.sysuri, Centralport{jserv.jprotocol.ctx, Centralport::regist}, req)
                    .Header(ssInf);
            RegistResp resp = commit<RegistResp>(q, err);
            ok(resp);
        }
        catch (const SemanticException& e) {
            anerror(e.what());
            err(MsgCode::Code::exSemantic, e.what(), {});
        }
        catch (const AnsonException& e) {
            anerror(e.what());
            err(MsgCode::Code::exGeneral, e.what(), {});
        }
        catch (const std::exception& e) {
            anerror(e.what());
            err(MsgCode::Code::exGeneral, e.what(), {});
        }
        catch (...) {
            anerror("Caught unknown exception.");
            err(MsgCode::Code::exGeneral, "Unknown Exception", {});
        }
      });
      query_thread.detach();
    }

    void asyquery_domconfig(const string& org, const string& domid, const OnOk& ok, const OnError& err) {
        std::thread query_thread([this, org, ok, err, domid]() {
            try {
                if (LangExt::isblank(ssInf.ssid)) {
                    loginWithUri(this->appsettings.sysuri, this->appsettings.centralUid,
                                 this->appsettings.centralPswd, this->appsettings.device, err);
                }

                if (LangExt::isblank(ssInf.ssid)) {
                    anwarn("Cannot login to "s + this->jserv.jserv());
                    err(MsgCode::Code::exSession, "Cannot login to "s + this->jserv.jserv(), {});
                    return;
                }

                if (!heartbeating) {
                    openLink(appsettings.sysuri);
                }

                header.Act(appsettings.sysuri, Centralport::regist, RegistReq::A::queryDomConfig, "query sync");

                RegistReq req;
                SynodeConfig dict;
                dict.org.orgId = orgid;
                dict.org.orgName = orgname;
                dict.domain = domid;

                req.a = RegistReq::A::queryDomConfig;
                req.market = market;
                req.diction = dict;

                anlog("Query Domain Config Request\n"s + ssInf.toBlock(*jserv.jprotocol.ctx));
                AnsonMsg<RegistReq> q = userReq(appsettings.sysuri, Centralport{jserv.jprotocol.ctx, Centralport::regist}, req)
                                        .Header(ssInf);

                anlog(q.toBlock(*jserv.jprotocol.ctx));
                RegistResp resp = commit<RegistResp>(q, err);
                andebug("asyquery_domconfig() ok: "s + resp.toBlock(*jserv.jprotocol.ctx));
                ok(resp);
            }
            catch (const SemanticException& e) {
                anerror(e.what());
                err(MsgCode::Code::exSemantic, e.what(), {});
            }
            catch (const AnsonException& e) {
                anerror(e.what());
                err(MsgCode::Code::exGeneral, e.what(), {});
            }
            catch (const std::exception& e) {
                anerror(e.what());
                err(MsgCode::Code::exGeneral, e.what(), {});
            }
            catch (...) {
                anerror("Caught unknown exception.");
                err(MsgCode::Code::exGeneral, "Unknown Exception", {});
            }
        });
        query_thread.detach();
    }

    /**
     * Switch registry / account. The caller must guarantee no query is in flight
     * (example.slint: UserProfile.model.regist_busy).
     */
    void reset_session(const string& url) {
        setjserv(url);
        ssInf = SessionInf{};
        header.ssid.clear();   // Header() rebuilds when ssid is blank
    }
};

}
