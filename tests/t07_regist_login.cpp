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

namespace anson {

/** Hand written for the test: slots declared as SemanticException, holding DocsExceptions. */
class ExHolder : public Anson {
public:
    inline static const std::string _type_ = "io.odysz.anclient.t07.ExHolder";
    shared_ptr<SemanticException> ex;
    vector<shared_ptr<SemanticException>> exs;

    ExHolder() : Anson() { Type(_type_); }
};

inline static void register_exholderAst(JsonOpt* ctx) {
    AnsonAst * ast = createAST <ExHolder, AnsonAst> (
        *ctx->asts, Anson::_type_, map <string, AnsonField> {
        {"ex", {.dataAnclass=SemanticException::_type_, .isptr="true"} },
        {"exs", {.dataAnclass="list<shared_ptr<"s + SemanticException::_type_} },
       });

    entt::meta_factory <anson::ExHolder> ()
        .type(ast->enttypeid)
        .base<Anson>()
        .data<&anson::ExHolder::ex>("ex")
        .data<&anson::ExHolder::exs>("exs")
        ;

    ast->get_field_instance = [ast, ctx](const IJsonable& ans, const string& fieldname) -> meta_any {
        auto& concrete = static_cast<const ExHolder&>(ans);
        if ("ex" == fieldname)
            return entt::forward_as_meta(concrete.ex);
        if ("exs" == fieldname)
            return entt::forward_as_meta(concrete.exs);
        if (ctx->has_ast(ast->baseAnclass))
            return ctx->ast<AnsonAst>(ast->baseAnclass)->get_field_instance(ans, fieldname);
        return { };
    };
}

}

/** DocsException is a SemanticException, written as java's: excode and reasons. */
TEST(T07_REGIST_LOGIN, DocsException) {
    AstMap asts;
    JsonOpt opts{&asts};
    register_t07(opts);

    DocsException x;
    x.excode = DocsExcode::DeviceUnknown;
    x.reasons = {"X0001", "zsu"};

    string json = x.toBlock(opts);
    aninfo(json);
    ASSERT_TRUE(json.starts_with(R"({"type": "io.odysz.semantic.tier.docs.DocsException")"));
    ASSERT_NE(string::npos, json.find(R"("excode": 82)"));
    ASSERT_NE(string::npos, json.find(R"("reasons": ["X0001","zsu"])"));

    DocsException y;
    ASSERT_TRUE(Anson::from_json(json, y, &opts));
    ASSERT_EQ(DocsExcode::DeviceUnknown, y.excode);
    ASSERT_EQ((vector<string>{"X0001", "zsu"}), y.reasons);

    // thrown, and caught as a SemanticException
    try {
        throw y;
    } catch (const SemanticException& e) {
        ASSERT_EQ(DocsExcode::DeviceUnknown, e.excode);
        ASSERT_EQ(DocsException::_type_, e.anclass);
    }
}

/** A slot declared as SemanticException holds a DocsException, by its "type" (anson.cmake 0.1.6). */
TEST(T07_REGIST_LOGIN, PolymorphDocsException) {
    AstMap asts;
    JsonOpt opts{&asts};
    register_t07(opts);
    register_exholderAst(&opts);

    string json = R"({"type": "io.odysz.anclient.t07.ExHolder",
        "ex": {"type": "io.odysz.semantic.tier.docs.DocsException", "reasons": ["X0001", "zsu"], "excode": 82},
        "exs": [{"type": "io.odysz.semantics.x.SemanticException", "excode": 91},
                {"type": "io.odysz.semantic.tier.docs.DocsException", "reasons": ["X0001", "X"], "excode": 81}]})";

    ExHolder h;
    ASSERT_TRUE(Anson::from_json(json, h, &opts));

    auto check = [](const ExHolder& h) {
        ASSERT_TRUE(h.ex);
        auto dx = dynamic_pointer_cast<DocsException>(h.ex);
        ASSERT_TRUE(dx) << "ex is not a DocsException";
        ASSERT_EQ(DocsExcode::DeviceUnknown, dx->excode);
        ASSERT_EQ((vector<string>{"X0001", "zsu"}), dx->reasons);

        ASSERT_EQ(2, h.exs.size());
        ASSERT_FALSE(dynamic_pointer_cast<DocsException>(h.exs[0]));
        ASSERT_EQ(DocsExcode::SemanticsError, h.exs[0]->excode);
        auto d1 = dynamic_pointer_cast<DocsException>(h.exs[1]);
        ASSERT_TRUE(d1) << "exs[1] is not a DocsException";
        ASSERT_EQ(DocsExcode::DeviceNotSynced, d1->excode);
        ASSERT_EQ((vector<string>{"X0001", "X"}), d1->reasons);
    };
    check(h);

    // written with the subclass "type"s, and read back
    string json2 = h.toBlock(opts);
    aninfo(json2);
    ASSERT_NE(string::npos, json2.find(R"("ex": {"type": "io.odysz.semantic.tier.docs.DocsException")"));

    ExHolder h2;
    ASSERT_TRUE(Anson::from_json(json2, h2, &opts));
    check(h2);
}
