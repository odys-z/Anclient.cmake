/**
 * regist_login's replies, offline: what SessionClient::regist_login() parses from a synode.
 *
 * - ok: AnSessionResp.profile, a shared_ptr<JProfile>, holds the DocProfile named by its "type"
 *   (anson.cmake 0.1.6 polymorphism), and the device id is in ssInf.device;
 * - ext: a coded rejection, the message of the reply is a DocsException,
 *   as semantic.jserv's AnSession writes with err(MsgCode.ext, e.toBlock()).
 *
 * The replies are the shape of semantic.jserv 1.5.63 / DocsExceptionTest. A live test needs a synode.
 */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#endif

#include <gtest/gtest.h>
#include <entt/meta/meta.hpp>
#include <entt/meta/factory.hpp>

#include <io/odysz/jprotocol.h>
#include <io/odysz/entt_jserv.h>
#include <io/odysz/anson.h>
#include <io/odysz/gen/doctier.hpp>

#include "io/odysz/gen/semantier.hpp"
#include "io/odysz/clients.h"

using namespace std;
using namespace anson;

namespace {

void register_t07(JsonOpt& opts) {
    register_jserv(&opts);
    register_semantier(&opts, "ast/");
    register_doctier(&opts, "ast/");
}

}

/** A request of regist_login: a, deviceId, devname. */
TEST(T07_REGIST_LOGIN, Request) {
    AstMap asts;
    JsonOpt opts{&asts};
    register_t07(opts);

    AnSessionReq req{};
    SessionClient::format_sessionReq(req, "ody", "123456", "X0001");
    req.a = AnSessionReq::A::registLogin;
    req.devname = "ody's phone";

    AnsonMsg<AnSessionReq> msg{Port{&opts, Port::session}};
    msg.Body(req);
    string json = msg.toBlock(opts);
    aninfo(json);

    ASSERT_NE(string::npos, json.find(R"("a": "regist_login")"));
    ASSERT_NE(string::npos, json.find(R"("deviceId": "X0001")"));
    ASSERT_NE(string::npos, json.find(R"("devname": "ody's phone")"));
}

/** ok: the profile is a DocProfile, the device id in ssInf.device. */
TEST(T07_REGIST_LOGIN, ReplyProfile) {
    AstMap asts;
    JsonOpt opts{&asts};
    register_t07(opts);

    string reply = R"({"type": "io.odysz.semantic.jprotocol.AnsonMsg", "code": "ok", "port": "session",
        "body": [{"type": "io.odysz.semantic.jsession.AnSessionResp", "a": null, "m": null, "uri": null,
                  "ssInf": {"type": "io.odysz.semantics.SessionInf", "ssid": "s001", "uid": "ody",
                            "ssToken": "tk", "device": "X0001"},
                  "profile": {"type": "io.odysz.semantic.tier.docs.DocProfile",
                              "home": null, "orgId": "ura", "customExt": null,
                              "domain": "zsu", "synode": "X", "webroot": null, "servroot": null,
                              "device": {"type": "io.odysz.semantic.tier.docs.Device",
                                         "id": "X0001", "synode0": "X", "devname": "ody's phone",
                                         "tofolder": null, "org": "ura"}}}],
        "version": "1.1", "seq": 0})";

    AnsonMsg<AnSessionResp> msg{&opts};
    ASSERT_TRUE(Anson::from_json(reply, msg, &opts));
    ASSERT_EQ(MsgCode::Code::ok, msg.code);

    AnSessionResp& resp = msg.Body();
    ASSERT_EQ("X0001", resp.ssInf.device);

    ASSERT_TRUE(resp.profile);
    auto profile = dynamic_pointer_cast<DocProfile>(resp.profile);
    ASSERT_TRUE(profile) << "profile is not a DocProfile";
    ASSERT_EQ("ura", profile->orgId);
    ASSERT_EQ("zsu", profile->domain);
    ASSERT_EQ("X", profile->synode);
    ASSERT_EQ("X0001", profile->device.id);
    ASSERT_EQ("X", profile->device.synode0);
}

/** ext: the message is a DocsException, with the code and the reasons. */
TEST(T07_REGIST_LOGIN, ReplyRejected) {
    AstMap asts;
    JsonOpt opts{&asts};
    register_t07(opts);

    string reply = R"({"type": "io.odysz.semantic.jprotocol.AnsonMsg", "code": "ext", "port": "session",
        "body": [{"type": "io.odysz.semantic.jprotocol.AnsonResp", "a": null, "uri": null,
                  "m": "{\"type\": \"io.odysz.semantic.tier.docs.DocsException\", \"reasons\": [\"X0001\", \"zsu\"], \"excode\": 82}"}],
        "version": "1.1", "seq": 0})";

    AnsonMsg<AnSessionResp> msg{&opts};
    ASSERT_TRUE(Anson::from_json(reply, msg, &opts));
    ASSERT_EQ(MsgCode::Code::ext, msg.code);

    DocsException x;
    ASSERT_TRUE(Anson::from_json(msg.Body().m, x, &opts));
    ASSERT_EQ(DocsExcode::DeviceUnknown, x.excode);
    ASSERT_EQ((vector<string>{"X0001", "zsu"}), x.reasons);

    DocsException upgrade;
    ASSERT_TRUE(Anson::from_json(
        R"({"type": "io.odysz.semantic.tier.docs.DocsException", "reasons": null, "excode": 80})", upgrade, &opts));
    ASSERT_EQ(DocsExcode::UpgradeClient, upgrade.excode);
    ASSERT_TRUE(upgrade.reasons.empty());
}
