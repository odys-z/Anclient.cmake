#include "io/odysz/gen/anclient_settings.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN     // excludes OLE/COM/RPC stuff → no rpcndr.h
#define NOMINMAX                // prevents min/max macro clashes
#endif

#include <gtest/gtest.h>
#include <entt/meta/meta.hpp>
#include <entt/meta/factory.hpp>
#include <nlohmann/json.hpp>

#include <io/odysz/jprotocol.h>
#include <io/odysz/entt_jserv.h>
#include <io/odysz/gen/doctier.hpp>
#include <io/odysz/gen/registry.hpp>

#include "io/odysz/semantier.h"
#include "io/odysz/clients.h"
#include "../src/io/odysz/gen/anclient_settings.hpp"

#include "testservs.h"

using namespace std;
using namespace std;
using namespace anson;
using namespace entt;
using namespace entt::literals;

/** Starts regist-central from its package, see testservs.h, or uses the one running at localhost:8999. */
class T04_Registry : public anclient_test::RegistCentralSuite {};

TEST_F(T04_Registry, PING_Local) {
    // The regist-central test app, Semantic-Network/registration/jserv: its WEB-INF/settings.json port,
    // regist-vol/system.sqlite a_users admin, c_syndomx org.my/edu-x.
    string setting_json = "settings/test-regist-central.json";

    AstMap asts;
    JsonOpt opts{&asts};
    register_jserv(&opts);
    register_anclient_cmake(&opts, "ast/");
    register_centralclientier(&opts, "ast/");

    OnError errctx = [](MsgCode c, const string& e, const vector<string>& a) {
        anerror(std::format("Error code {}, error: {}", MsgCode::to_string(c.valeur), e));
    };

    AnclientSettings settings;
    Anson::from_file(setting_json, settings, &opts);

    JServUrl jserv{settings.regiserv, &opts};
    ASSERT_EQ("regist-central", jserv.jprotocol.protocolpath);

    Clients::if_verbose = true;
    AnsonResp resp = Clients::pingLess(jserv, "Anson.cmake/test", "TEST Echo...", errctx);

    ASSERT_EQ("TEST Echo...", resp.m);
}

TEST_F(T04_Registry, PING_Central) {
    // The regist-central test app, Semantic-Network/registration/jserv: its WEB-INF/settings.json port,
    // regist-vol/system.sqlite a_users admin, c_syndomx org.my/edu-x.
    string setting_json = "settings/test-regist-central.json";

    AstMap asts;
    JsonOpt opts{&asts};
    register_jserv(&opts);
    register_anclient_cmake(&opts, "ast/");
    register_centralclientier(&opts, "ast/");

    OnError errctx = [&opts](MsgCode c, const string& e, const vector<string>& a) {
        anerror(std::format("Error code {}, error: {}", AnsonJavaEnumAst::name<MsgCode>(&opts, c), e));
    };

    AnclientSettings settings;
    Anson::from_file(setting_json, settings, &opts);

    JServUrl jserv{settings.regiserv, &opts};
    ASSERT_EQ("regist-central", jserv.jprotocol.protocolpath);

    Clients::if_verbose = true;
    AnsonResp resp = Clients::pingLess(jserv, "Anson.cmake/test", "TEST Echo...", errctx,
                                       // A::inet from remote is not allowed
                                       EchoReq::A::echo);

    ASSERT_EQ(("Echo with unhandled act: "s + EchoReq::A::echo), resp.m);
}
